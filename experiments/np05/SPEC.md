# NP-05 — FreeRTOS MPSC mailbox boundary, isolated compile-only

Date: 2026-11-05. Verified clean baseline NP-04 `225b9c0`; isolated
branch `lab/np05-freertos-mpsc-owner-20261105`.

## Confirmed dependencies and SDK contract

- NP-04 `np04_bus` is strictly one-producer/one-owner, not safe to post
  directly from multiple tasks/ISRs. Its NP-03 worker and callback witnesses
  are host assertions. No FreeRTOS worker lifetime proof exists.
- Installed ESP-IDF v5.5.6 `components/freertos/FreeRTOS-Kernel/include/
  freertos/queue.h` declares `xQueueCreateStatic` (when static allocation
  enabled), `xQueueSendToBack` with a timeout, `xQueueReceive`, and
  `errQUEUE_FULL`. This is not a verified hardware behavior claim.
- The local S3 SDK configuration supports static FreeRTOS allocation.

## Architecture and invariants

- A *separate* fixed-size MPSC mailbox receives copied `np04_event` from
  multiple task producers. No task producer may access NP-04/03/02/01.
- Backend interface has `send_zero_wait`, `receive_zero_wait` callbacks:
  `SEND_OK`, `SEND_FULL` or `SEND_FAULT`; `RECEIVE_OK`,
  `RECEIVE_EMPTY` or `RECEIVE_FAULT`. Actual SDK port wraps an
  `xQueueCreateStatic(8, sizeof(np04_event),...)` with
  `xQueueSendToBack(...,0)` and `xQueueReceive(...,0)`. It does not
  create any task, socket or network connection.
- Mailbox `atomic_uint sticky` latches WIFI_LOST, OVERFLOW or FAULT, even
  when queue full. Task producer can `np05_post`, `np05_wifi_lost` or
  `np05_fault` without blocking. Events must have valid kind and nonzero
  ticket fields. No ISR API: ISRs are explicitly unsupported in NP-05.
- Only serialized owner `np05_owner_pump` can translate mailbox events to
  NP-04. It checks fault/loss flags before and after receiving and processing;
  it posts exactly one event to NP-04 then consumes exactly one NP-04 step.
  Invariants: at most one NP-04 producer, exact tickets forwarded unchanged,
  strict NP-03 witness order retained, no missing-event retry or replay.
- Owner-only `np05_owner_start/run/publish` gate NP-04 operations with fresh
  sticky checks. An observed overflow, failure, or uncertain partial
  admission -> NP-02 global quarantine. A sticky loss triggers NP-04
  stop/drain. No positive release proof is emitted by mailbox itself.
- The SDK wrapper and mock queue are kept separate: platform queue return
  codes are checked; errors do not silently become empty queue. No heap
  is used by the NP-05 core and SDK queue wrapper.
- `np05` does not implement task creation, cancellation, join,
  callback-unregistration, wall clock, durable epochs or actual deadlines.
  `DEADLINE` event is an externally asserted owner notification only.
  Mock positive JOINED/QUIESCED checks are NOT platform proofs.
- MPSC concurrency correctness is tested on Mac via a mutex-protected
  bounded fake queue and pthread producers; this does not prove ESP32
  multicore/ISR behavior, queue lifetime or memory pressure.
- The real SDK port deliberately provides no mechanism to certify
  worker termination. A future SDK executor must independently establish
  terminal worker state and callback quiescence before changing this gate.

## Security limitations and acceptance gates

The queue cannot atomically cancel a blocking `esp_http_client_perform` or
prevent TCP bytes already queued. A Wi-Fi loss racing a successful owner
admission/publication remains unresolved. A stalled owner may never drain.
The SDK queue must not be deleted while producers remain running. Memory
reset/power-loss discards sticky bits and tickets. No direct production
network integration is permitted.

1. Commit SPEC and independent oracle before code; no untested shortcuts.
2. Host negative and concurrent tests with Clang/ASan/UBSan + static
   analysis; mutation tests that catch intentionally removed error guards.
3. Compile SDK wrapper and core against actual ESP-IDF v5.5.6 in an inert
   `app_main`; do not claim HIL.
4. Regress NP-01..04, TGCM and S3 host; build baseline diagnostic image.
5. Document exact changed files, results and unresolved blockers.
6. All hardware Flash/eFuse, Dahua, Telegram network and auto-delete OFF.
