# NP-06 — task safe-point and callback-quiescence boundary, host model + SDK compile

2026-11-05. Verified repository starting point: clean NP-05 branch HEAD
`e723882` (not the previously reported `3cb0eee`). Isolated branch:
`lab/np06-worker-quiescence-20261105`.

## Actual evidence from inspected ESP-IDF v5.5.6

- `freertos/task.h` declares `xTaskCreateStatic` (delegates to
  `xTaskCreateStaticPinnedToCore`), `vTaskDelete`, task notifications.
- `vTaskDelete` removes task from scheduling; idle task can be responsible
  for resource reclamation. An earlier "I am about to exit" notification
  **cannot certify** that a self-deleting task has finished or its TCB has
  been reclaimed. ESP-IDF does not expose a pthread-like join API.
- NP-03 `WORKER_EXITED` is a **stronger** condition than "persistent worker
  waiting between jobs". NP-06 MUST NOT feed `np03_worker_joined(true)` from
  a parked persistent task.
- Existing NP-05 mailbox and NP-04 owner are separate, still compile-only.
  NP-06 does not alter or wire any production `app_main` code.

Official API documentation:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/system/freertos_idf.html

## Scope and lifecycle

Implement a one-shot, statically allocated per-ticket **safe-point model**:
- States (C11 atomic): EMPTY -> BOUND -> ACTIVE -> PARKED -> ELIGIBLE,
  or irrevocable QUARANTINED.
- Owner initializes once and binds exact nonzero `tp_ticket` with initial
  monotonic tick and bounded deadline 1..INT32_MAX ticks, **before** worker
  notification; there is no reset/rebind or safe reuse within a boot.
- Worker begins exactly once, executes only a synthetic callback in the
  isolated SDK harness, then reports PARKED. No network, HTTP handle,
  Dahua, Telegram or real task cancellation is integrated.
- Owner's `stop` atomically **closes admission to callbacks**, no matter
  whether a worker has begun. A STOP bit and active reference counter
  occupy one atomic 32-bit word. A callback may obtain a reference only
  by successful CAS while STOP is clear. After STOP, no new references
  can be acquired. Callback code must release each acquired reference.
- `owner_verify` reaches ELIGIBLE only if STOP is set; worker has
  reported PARKED; callback count is zero; and **two independently
  supplied platform witness callbacks** report VERIFIED: (a) worker
  is not referencing operation-owned objects and (b) callbacks were
  deregistered and their external producers drained. PENDING -> WAIT;
  FAILED/invalid -> sticky QUARANTINED.
- SDK port intentionally supplies **no VERIFIED witnesses**. It
  declares only a persistent static worker harness (a
  `xTaskCreateStatic` task looping on `ulTaskNotifyTake`) and a
  tick reader (`xTaskGetTickCount`). The worker task remains alive;
  idling/notification is **not** a true join and cannot by itself
  satisfy NP-03's `WORKER_EXITED`.
- Owner deadline is driven by explicit monotonic `now_ticks` calls;
  wrap-aware unsigned subtraction with bounded timeout. Expiry
  irreversibly quarantines. There is no internal alarm; a wedged owner
  cannot observe a deadline without an independent watchdog.
- All state and callback gate memory is permanent until reboot, even if
  stop/quarantine occurs; a callback racing after STOP must safely
  encounter a still-live gate. No forced delete of a task or queue.
- Error, stale generation, duplicate begin/park, counter underflow and
  illegal transitions never authorize release. Exact-ticket checks
  prevent late callbacks from affecting a newly bound operation
  (there is no reuse here).
- No positive `ELIGIBLE` claim is sent to NP-03/NP-05. This is a
  **contract candidate**, not production worker integration.

## Threats and non-goals

- Callback admission gate prevents stale handlers from dereferencing
  operation resources only if **every callback path calls it first**.
  Uninstrumented SDK/event-loop callbacks, in-flight dispatch and
  registration lifetime are NOT certified by an atomic counter.
- Host witness returns are assertions by injected mocks; they are NOT
  independent proof on actual ESP32. The real SDK stub returns
  PENDING and cannot approve release. No actual callback unregister
  function is called.
- C11 atomic host tests do not establish FreeRTOS SMP/ISR behavior.
  One task consumes jobs; this is NOT a joinable/deletable worker.
- Power loss resets state, including quarantine. No durable epoch,
  exactly-once HTTP semantics, authentication of a witness, TLS close
  proof, Wi-Fi admission barrier or hardware watchdog.
- No worker can be forcefully terminated during a blocking I/O call.
  Failure to reach safe point before deadline quarantines; it does not
  justify freeing resources used by the stuck task.

## Required gates

1. Commit this SPEC plus independent test oracle BEFORE code.
2. Implement model+static-task SDK harness in isolated `experiments/np06`.
3. Host unit, adversarial callback-race, tick-wrap and negative cases,
   ASan/UBSan + Clang analyzer; mutation controls for stop/expiry.
4. Compile/link against actual ESP-IDF v5.5.6 Xtensa headers in inert
   independent target, with source-object confirmation.
5. Regress NP-01 through NP-05, TGCM and S3 host; diagnostics build.
6. No device flashing, Dahua API, TLS networking, eFuse, Flash, OTA
   or production secrets. Outcome can be only HOST VERIFIED,
   SDK COMPILE/LINK ONLY, HIL NOT RUN, PRODUCTION BLOCKED.

## Post-oracle security review supplements

Added R38–R42 without weakening W01–W37: no static task creation after STOP,
failed static-task create must not leave a live handle, missing real witnesses
cannot grant eligibility, active callbacks after PARKED still block release,
and deadline is terminal after repeated STOP. Actual FreeRTOS deletion,
true platform callback unregister and HIL remain NOT IMPLEMENTED.
