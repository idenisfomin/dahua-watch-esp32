# NP-02 — serialized executor evidence gate (host-only)

Date: 2026-11-05. Base: clean Git HEAD 54de687, branch lab/np02-host-executor-evidence-20261105.

## Verified dependencies
- Existing NP-01 `experiments/np01/transport_owner.[ch]` is a single-owner, RAM-only state machine; its `tp_finish(...,retired=true)` accepts a caller-provided release assertion.
- ESP-IDF v5.5.6, checked local header: `esp_http_client_close`, `esp_http_client_cleanup` return `esp_err_t`. `esp_http_client_cancel_request` closes **and reopens** a socket, so even `ESP_OK` is not final retirement proof.
- Existing S3 HTTPS adapters discard close/cleanup return values. They are NOT modified by NP-02.

## Purpose
Introduce a *simulated* single-owner evidence protocol BETWEEN a future platform executor and NP-01. No actual ESP-IDF APIs, network, sockets, TLS, threads, allocation, flash, Dahua, Telegram or firmware wiring. A fake evidence event is NOT hardware evidence.

## Serialized ownership / operations
- One zero-initialized `np02_gate` initialized once and bound to an initialized `tp_owner`. This owner and gate are invoked **only by the same serialized task**. No thread safety is claimed.
- `tp_start` produces unique `tp_ticket {epoch, serial, owner_id}`. Attach the ticket before starting any real I/O (future atomic admission/executor integration MUST enforce this).
- Maximum TP_MAX_OPS=8 live evidence slots. Only exact ticket matching can mutate a slot. Old callbacks are stale; they cannot retire a new ticket or affect a new epoch.
- `tp_wifi_lost` must be applied synchronously by the serialized owner before new admissions. `np02_cancel_next` returns NP-01 one-shot cancellation intent. The intent is NOT a resource-release acknowledgement.
- `np02_cancel_result` records whether dispatch was accepted. Rejection enters QUARANTINED; accepted dispatch alone NEVER retires.
- **Strict evidence order** for each ticket:
  1. `IO_RETURN` with externally asserted `TP_KNOWN_SUCCESS` or `TP_KNOWN_NO_EFFECT` (any `TP_AMBIGUOUS` -> QUARANTINED).
  2. `CLOSE_OK` (HTTP connection close completed; failures -> QUARANTINED).
  3. `CLEANUP_OK` (handle cleanup completed; failures -> QUARANTINED).
  4. `WORKER_EXITED` (platform-proven worker no longer references resources).
  5. `CALLBACKS_QUIESCED` (platform-proven no callback can reference freed resources).
- Evidence from wrong order or repeated stage for a live ticket enters sticky QUARANTINED. A complete evidence chain allows `np02_publish` to call `tp_finish(...,retired=true)` once; in DRAINING result is dropped.
- `np02_publish` before complete evidence returns WAIT, never fakes retirement. Explicit `np02_deadline` for a live operation quarantines; there is no actual timer in this model.
- `np02_witness_error` conservatively quarantines any live ticket (e.g., SDK cleanup error, queue overflow, callback failure, unknown resource state). Quarantine cannot be cleared by a late success or reinit.
- No automatic network or side-effect retries exist. The `TP_KNOWN_NO_EFFECT` result is an external claim, **not** authorization to retry. Real Dahua deletes remain blocked.

## Limitations and HIL gates
1. All evidence events are synthetic assertions by a caller; no authenticated or independent proof of actual socket/HTTP/TLS destruction, worker termination, callback quiescence, or Wi-Fi binding.
2. The gate cannot stop a blocked HTTP read/write; it does not call ESP-IDF. It does not create or join a FreeRTOS task.
3. It cannot protect against task races, lost/overflowed queues, memory corruption, manual memory zeroing, reboot or power loss.
4. A platform executor must establish that no API is called concurrently on a handle in unsafe ways, and must implement checked close/cleanup status, bounded timeout, watchdog and error propagation.
5. Without a verified serialized transport and Wi-Fi admission barrier and physical test, FR-01 reconnect and production remain BLOCKED.

## Exit criteria
- Commit this design and frozen negative oracle BEFORE code.
- Unit scenarios, negative tests, ASan/UBSan, Clang static analysis and ESP32-S3 cross-compilation pass.
- Existing NP-01, FR-01 and TGCM regression pass; standalone S3 diagnostic build passes only as existing baseline, not proof of NP-02 integration.
- Final status: HOST VERIFIED (synthetic evidence only), HIL NOT RUN, PRODUCTION BLOCKED.

## Post-oracle security review: unaddressed global-event loss
A per-ticket `witness_error(ticket)` cannot react safely to a queue overflow
that destroys the ticket as well as the event. The new `np02_global_fault()`
provides a serialized-owner-only sticky quarantine without a ticket.
Review supplements S33–S35 were added AFTER the frozen E01–E32 oracle.
A future task/ISR-safe sticky overflow flag and owner polling barrier remain
UNIMPLEMENTED; the model does not itself detect loss.
