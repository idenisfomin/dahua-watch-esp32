# NP-08: isolated owned ESP-IDF loop and producer quiescence

Date 2026-11-05. Verified clean NP-07 HEAD `f9ad286`, new branch
`lab/np08-private-loop-quiescence-20261105`. This contract and oracle
MUST be committed before code.

## Verified upstream facts (ESP-IDF v5.5.6)

- `esp_event_loop_args_t.task_name=NULL` creates a custom event loop
  without dedicated dispatch task; only explicit `esp_event_loop_run()`
  dispatches events. `esp_event_loop_run()` is not a bounded WCET.
- `esp_event_handler_instance_unregister_with()` can defer handler node
  cleanup when invoked inside its own callback. NP-08 therefore forbids
  unregister while its owner is dispatching.
- The SDK `esp_event_loop_delete()` deletes its queue, handlers and loop;
  the source also calls `vTaskDelete()` only when it has a dedicated task.
  NP-08 explicitly requests no dedicated task.
- The SDK `esp_event_post_to(...,0)` can fail when its queue is full;
  failure and reference lifetime cannot be silently ignored.
- No SDK API here proves a persistent unrelated HTTP/FreeRTOS worker has
  exited, TCP/TLS cleanup or lack of uninstrumented callbacks.
- NP-06 atomic STOP/refcount gate and NP-07 release witnesses are
  independent host-only models. NP-08 will not issue NP-03 WORKER_EXITED,
  NP-07 CALLBACKS_DRAINED nor release new TCP/TLS operations.

## Owner-only deterministic topology

- Boot-lifetime `np08_lifecycle`: ZERO -> READY -> REGISTERED ->
  STOPPED -> UNREGISTERED -> RETIRED; failure -> QUARANTINED forever.
  The object is initialized once and bound to exact nonzero NP-01 ticket
  BEFORE other producers start. No reinitialize, no reuse during same boot.
- Only ONE serialized owner can call create/register, run, stop,
  unregister and delete. `owner_busy` detects synchronous reentry;
  **it is not a cross-task mutex**. SDK client must uphold topology.
- All task-producers must call `np08_begin_post` to acquire a CAS lease
  before accessing the loop, then `np08_end_post` after SDK post returns.
  Highest atomic bit = STOP; lower 31 bits = active producer leases.
  Stop atomically prevents future leases. Every acquired lease must
  be ended even if SDK post fails. A full/error SDK queue triggers
  sticky quarantine. No ISR. Raw loop-handle posting is forbidden.
- `np08_owner_dispatch_begin/end` wraps `esp_event_loop_run`.
  Only owner can dispatch; no other task or ISR may call that API.
  A custom registered trampoline calls a synthetic user callback
  only after acquiring NP-06 callback gate for same ticket; late
  or rejected callbacks never dereference operation-owned state.
- `np08_owner_stop` latches STOP. Owner may only unregister after
  STOP, zero producer leases, no currently running dispatcher,
  NP-06 STOP, NP-06 PARKED and zero NP-06 callback refs.
  Pending -> WAIT; invalid event lifecycle -> QUARANTINED.
- `np08_owner_unregistered` requires checked SDK unregister return
  ESP_OK. Successful unregister from outside dispatcher is recorded;
  model remains WAIT until `esp_event_loop_delete` also returns success.
  Owner can't delete from a callback or with producer leases.
- `np08_owner_retired` requires checked SDK loop delete response.
  RETIRED means this **owned test loop** was removed according to
  SDK API return values, not that any other SDK event loop, worker,
  HTTP client, TLS socket or callback is retired.
- On failed unregistration/deletion, model quarantines and MUST NOT
  attempt to reuse/free the callback context or permit retry. The
  remaining SDK resource is deliberately retained until reboot or
  separate recovery design. No `vTaskDelete` call in NP-08.
- Owner closes NP-06 callback admission by explicit
  `np06_owner_stop`. `PARKED` does not establish task exit.
- SDK port creates a dedicated custom event loop with task_name=NULL,
  registers exactly one instance, and holds instance handle until
  unregistered. It accepts synthetic callback only; no Wi-Fi/HTTP.
  It MUST NOT pretend to prove a real SDK callback barrier on hardware.
- A separate `np08_sdk_runtime_witness` returns PENDING regardless of
  host RETIRED; never automatically connect it to NP-07's externally
  supplied `np07_note_barrier(...,true)`.

## Fault and concurrency boundary

- All operations on lifecycle other than producer lease begin/end are
  owner-only, except STOP bit visibility; no host cross-owner calls.
- Producer lease count cannot safely be repaired after an unmatched
  end: underflow -> quarantine. Overflow -> quarantine.
- Tickets are exact immutable {epoch,serial,owner_id}. Stale tickets
  cannot mutate the current lifecycle.
- No external poster, ISR, other dispatcher, raw access to SDK handles,
  nested owner calls or external handler registrations are supported.
  Public structs exist for isolated build/testing but production must
  hide them behind an opaque API to enforce topology.
- No bounded wall-clock timeout or external watchdog yet. A stalled
  producer lease can prevent retirement indefinitely; owner must
  quarantine after an independently checked deadline at integration.
- ESP-IDF event loop creation uses heap internally; no heap sizing/HIL
  measurement exists. Default event loop is NEVER touched.
- Host tests simulate SDK calls, concurrency and failures. Compile
  against actual ESP-IDF v5.5.6 Xtensa headers, but no physical task
  or event-loop execution has been verified on silicon.
- No real Dahua / Telegram requests, auto-delete, Flash/eFuse/OTA,
  user configuration changes or device flashing.

## Acceptance

1. Freeze independent oracle before implementation (separate Git commit).
2. Implement owner model, SDK custom-loop adapter, strict mock SDK.
3. Negative tests for full queue, registration/unregister/delete errors,
   callback after STOP, leases stuck, reentry and stale tickets.
4. ASan/UBSan, analyzer, compile-only IDF, test mutations + review.
5. Regression NP01..07, TGCM, S3 autopilot and original S3 build.
6. Truthful status: host model verified, SDK compile/link only,
   HIL not run; production blocked.

## Post-oracle security review (R40–R43)

Added controlled self-stop during dispatch (must not unregister until
callback returns), an actual mock SDK post held in-flight while STOP is
asserted (must refuse loop deletion), delayed post after owner retirement
(must not read a freed SDK handle), and invalid callback event-base
injection (must quarantine before synthetic callback). These are host-only
assertions; the real ESP-IDF event loop has not executed on hardware.

## Post-review finding: failed SDK post before last lease release (R44)

A failed SDK post MUST latch owner quarantine before releasing its producer
lease. Otherwise owner may see zero leases before learning that a queue
submission failed and incorrectly unregister/delete the loop. R44 pauses
a real mock SDK post, triggers STOP, then injects a failure: the owner
MUST refuse unregister/delete. A successful post only means queued,
not guaranteed delivered; shutdown may discard pending queue entries.
