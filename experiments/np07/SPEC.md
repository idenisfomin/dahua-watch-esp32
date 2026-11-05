# NP-07 — resource release evidence contract and fault injection (2026-11-05)

Baseline: `lab/np06-worker-quiescence-20261105` at clean HEAD
`224e8ca`. Isolated branch: `lab/np07-resource-release-proof-20261105`.
This contract and independent ORACLE are frozen BEFORE implementation.

## Verified source contracts

- Real ESP-IDF v5.5.6: `esp_http_client_close()` returns transport
  close result; `esp_http_client_cleanup()` calls close internally,
  **ignores that close result**, frees handle and may report ESP_OK.
  `esp_http_client_cancel_request()` closes then **reopens** a socket,
  not safe lifetime retirement.
- `esp_event_handler_instance_unregister()` exists in
  `components/esp_event/include/esp_event.h`; its success is
  unregister acknowledgement, **not independently verified proof
  that an already-dispatched callback has finished**.
- NP-03 single-owner synthetic HTTP operation has
  `INIT → PERFORM → CLASSIFY → CLOSE → CLEANUP` and guards exact tickets.
  NP-03 stage `WORKER_EXITED` must NOT be certified by NP-06
  persistent task's `PARKED`.
- NP-06 one-shot session provides STOP+atomic callback refcount,
  PARKED, host-injected probes and fail-closed deadline. Its SDK probes
  return PENDING; no actual FreeRTOS join or callback drain is verified.
- Hardware firmware `app_main`, credentials, devices and production
  Dahua/Telegram traffic are out of scope.

Official SDK docs:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html
and `components/esp_event/include/esp_event.h` of inspected SDK.

## One-shot ledger contract

One zero-initialized, boot-lifetime `np07_release` is armed to an
**exact immutable** `{epoch,serial,owner_id}` and initialized NP-06
BOUND session. One synthetic HTTP handle can be recorded per ledger.

Separate evidence bits, append-only and atomic:
- INIT_CREATED (non-NULL HTTP handle)
- APPLICATION_VERIFIED (only known synthetic response classification)
- CLOSE_ATTEMPTED and CLOSE_OK (explicit close return code)
- CLEANUP_ATTEMPTED and CLEANUP_OK (not inferred from close)
- NP03_RUN_OK (separate complete NP-03 outcome)
- HANDLER_UNREGISTERED (exact event instance unregister success)
- CALLBACKS_DRAINED (independent, **host-injected** barrier proof)
- STICKY_FAULT (irreversible, never re-arm in same object)

A tracker exposes a `np03_http_backend` wrapper to observe actual
fake-backend calls. It forwards calls once and records outcomes;
no raw handle may be reused after cleanup. A transport/cleanup error
still attempts the remaining cleanup once; any error taints the ledger.
An error in perform or ambiguous application classification also
taints it. No retry or replay is allowed.

Owner verification calls NP-06's `np06_owner_verify` through
**two** distinct probes: worker_no_refs requires INIT, APPLICATION,
CLOSE_OK, CLEANUP_OK and NP03_RUN_OK; callbacks_unregistered requires
HANDLER_UNREGISTERED, CALLBACKS_DRAINED, STOP and zero active refs.
Both demand NP-06 PARKED. Mismatching ticket or invalid order never
approves release. Positive `ELIGIBLE` is a **host-only simulated
NO_RESOURCE_REFERENCES certificate**, not an SDK/FreeRTOS join and NOT
the NP-03 `WORKER_EXITED` transition.

A separate SDK event-port compiles the real
`esp_event_handler_instance_unregister()` API (default loop) with
exact `base,id,instance`. A successful unregister may mark
HANDLER_UNREGISTERED, but its standalone status stays **PENDING**:
it MUST NOT mark CALLBACKS_DRAINED. The platform barrier function
returns PENDING unconditionally until an independently specified,
instrumented FreeRTOS/event-loop quiescence mechanism exists.
This experimental port does not register live handlers.

## Security and concurrency boundaries

- NP-07 observes SDK statuses, not physical socket/mbedTLS resource
  reclamation. A successful cleanup does not prove absence of other
  pointers, TLS activity or remote side effects. The positive witness
  is only as trustworthy as the injected host callback and state.
- STOP gates only **instrumented** callbacks. A queued but not yet
  admitted callback and a raw SDK callback bypassing NP-06 would be
  invisible. No hardware quiescence established.
- Runtime fault can race a positive model decision. Admission and
  publication remain unprotected by a physical Wi-Fi/TCP barrier.
  Model objects survive quarantine and never auto-reset.
- One serialized owner and one HTTP worker; atomic evidence is used
  for publication between tasks. No multi-owner mutation or ISR.
- NP-07 never feeds `np03_worker_joined(true)`,
  `np03_callbacks_quiesced(true)` or `np03_publish`, and does
  not modify previous NP-01..NP-06 code.
- HIL, firmware integration, real sockets, Dahua, Telegram,
  auto-delete, eFuse, Flash, OTA are explicitly forbidden here.

## Acceptance

1. Commit SPEC and independent negative ORACLE before code.
2. Implement ledger, mock NP-03/NP-06 integration, fault injection
   and optional SDK unregister port with **PENDING** barrier.
3. Run host ASan/UBSan, Clang static analysis, negative mutations,
   races and stale-ticket checks. No claim beyond tested boundaries.
4. Build independent inert ESP-IDF v5.5.6 Xtensa target with
   `np07` source and event port; verify object compilation.
5. Regress NP-01..06, TGCM and S3 Autopilot, then sequential
   diagnostic S3 build. Document exact results and remaining blockers.
6. Outcome: HOST MODEL VERIFIED / SDK COMPILE-ONLY /
   HIL NOT RUN / PRODUCTION BLOCKED.

## Security-review additions after frozen oracle

Supplemental R37–R43: duplicate SDK unregister, failed external drain,
invalid SDK arguments, synthetic loss of CLOSE_OK/CLEANUP_OK/DRAIN evidence,
and a controlled pthread callback held alive while STOP and unregister
are processed. The atomic ledger is never cleared in production; the
last three tests explicitly corrupt a **test fixture** to simulate lost
status records and verify no release is issued. These tests do not prove
actual SDK event-loop deregistration or physical transport closure.
