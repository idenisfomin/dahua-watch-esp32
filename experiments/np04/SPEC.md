# NP-04 — bounded SPSC owner event queue and mock worker witnesses

2026-11-05. Start: verified clean NP-03 HEAD 65361f9 on branch
`lab/np03-http-sdk-lifetime-host-20261105`. Work isolated on
`lab/np04-serialized-owner-queue-20261105`.

## Confirmed facts

- NP-01 provides RAM-only single-owner epoch/tickets, NP-02 synthetic release
  evidence, NP-03 a synchronous one-shot HTTP handle model. None is production
  task ownership and none is called from the S3 `app_main`.
- Local ESP-IDF v5.5.6 is present; its real SDK HTTP API was compiled in NP-03.
- FreeRTOS queues are not inherently lossless: full queue must be handled.
  NP-04 does **not** instantiate a FreeRTOS queue or ISR.
- NP-03 `np03_worker_joined(...,true)` and `np03_callbacks_quiesced(...,true)`
  accept caller-supplied assertions; NP-04 uses explicit mock witness functions,
  not actual FreeRTOS task join or callback-unregistration primitives.

## Model contract / threat boundary

- Fixed 8-entry SPSC ring, one producer context and one serialized owner
  consumer. C11 `atomic_uint` read/write cursors, release/acquire ordering;
  event data are plain C objects protected by publication barriers.
- A separate sticky `atomic_uint` flag records WIFI_LOST, OVERFLOW or FAULT.
  Producer sets WIFI_LOST flag directly, not in the bounded ring, so it is not
  discarded when the ring is full. Invalid/failed producer submissions mark
  sticky fault. The owner prioritizes sticky faults before events.
- `np04_post` is nonblocking (no heap/wait/SDK); queue full sets
  `OVERFLOW` and returns FULL. Overflow is unrecoverable within a boot.
- Events contain the exact NP-01 ticket `{epoch,serial,owner_id}`.
  Only JOINED, QUIESCED and DEADLINE are accepted. WIFI_LOST is signalled
  out-of-band; synthetic data/events cannot directly assert `retired=true`.
- `np04_owner_step` is single-owner only. On overflow/fault it forwards
  `np02_global_fault` and quarantines without consuming stale events.
  It checks WIFI_LOST before consuming events and passes it into NP-03
  (`np03_wifi_lost`), transitioning to DRAINING/OFFLINE as appropriate.
- JOINED/QUIESCED event is **only an invitation to check** a configured
  witness `proof(context,ticket)`. VERIFIED is a host mock assertion;
  PENDING leaves NP-03 unchanged and requires a new notification;
  FAILED quarantines. Strict NP-03 phase order is retained. DEADLINE
  quarantines for a live exact ticket and ignores stale ticket.
- Owner-only entrypoints `np04_owner_start` and `np04_owner_run`
  sequence TP start -> NP02 attach -> NP03 bind and the one-shot HTTP
  invocation. They inspect sticky flags before and after entry, and
  quarantine on incomplete transactional setup or faults.
- Only `np04_owner_publish` may invoke NP-03 publication from NP-04,
  after a fresh sticky check. The producer cannot publish, start or access
  NP-01/02/03. No retries/replay or Dahua changes.
- Sticky flags never clear and gate initialization cannot repeat in the same
  live zero-initialized object. A separate reboot resets RAM and is **not**
  a secure recovery or proof of previous cleanup.

## Concurrency and explicit unresolved races

- SPSC requires exactly one producer; one task and an ISR simultaneously
  are MPSC and NOT supported. Do not call this code from an ISR.
- Owner functions are NOT thread-safe or concurrent with themselves.
  The producer cannot mutate NP-01/NP-02/NP-03. The model's C11 atomics
  cover only queue publication and sticky flags.
- If loss occurs **during** blocking `np03_run_once`, the owner only
  observes the sticky flag after I/O returns. No hard real-time cancellation
  or network admission barrier is established. A second direct caller of
  NP-01/NP-03 can bypass this model.
- Even after `WORKER_JOINED` and `CALLBACKS_QUIESCED` mocked VERIFIED,
  there is no actual FreeRTOS task destruction/callback quiescence proof.
- C11 atomics on actual Xtensa silicon and multi-core/ISR deployment,
  FreeRTOS scheduling and memory barriers require separate HIL and
  target-specific evaluation.

## Acceptance

1. Commit SPEC and frozen independent oracle before implementation.
2. Implement bounded no-heap queue and owner bridge; check all adverse
   conditions and preserve old NP-01/02/03.
3. Run host oracle, ASan/UBSan, Clang analyzer, cross-compile with Xtensa,
   and independent ESP-IDF inert target compile/link.
4. Include genuine pthread SPSC overlap exercise if available; do not
   generalize it to multicore/ISR correctness.
5. Run NP-01/02/03 and TGCM/S3 host regression; report compilation separately.
6. Device/Flash/eFuse/Dahua/Telegram untouched. Outcome may be only
   HOST-MODEL VERIFIED, SDK COMPILE-ONLY, HIL NOT RUN,
   PRODUCTION BLOCKED.

## Security review additions (after oracle freeze)

- Added independent review tests R34–R37: uint cursor wrap, reentrant
  owner call, sticky fault asserted inside witness, Wi-Fi loss injected
  during synchronous mock perform. No oracle expectations were changed.
- The latter confirms only post-call detection; a real blocking TLS/HTTP
  operation may transmit after the loss signal and before the owner acts.
  A production-grade admission barrier needs a platform-level protocol.
- A sticky loss arriving between the last owner check and caller receipt,
  or after model publication, cannot be made atomic by this SPSC bus.
  Report as blocker, not as proof of exact-once stop/reconnect.
