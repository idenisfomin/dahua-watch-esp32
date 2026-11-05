# NP-05 independent oracle — frozen before code

All success results of mock join/callback witnesses are **synthetic**;
no actual FreeRTOS join, TLS cancellation or hardware quiescence.

| ID | Stimulus | Predeclared expectation |
| --- | --- | --- |
| M01 | Clean zero-init mailbox and valid backend | OK, sticky 0 |
| M02 | Null/uninitialized dependencies | INVALID; no SDK calls |
| M03 | Re-initialize live mailbox | BLOCKED; no reset |
| M04 | Single task producer sends valid JOINED | backend called once, copied event |
| M05 | Producer sends JOINED then QUIESCED | FIFO forwarded one-by-one through NP-04 |
| M06 | Owner worker mocked cleaned and both proofs verified | Publish allowed only after both |
| M07 | Premature publish/only JOINED | WAIT; ticket stays active |
| M08 | Backend send FULL | sticky OVERFLOW, global quarantine at owner |
| M09 | Backend send FAULT | sticky FAULT, fail-closed |
| M10 | Backend receive FAULT | quarantine, not EMPTY |
| M11 | Backend receive EMPTY | EMPTY; no NP-04 event |
| M12 | Wi-Fi lost while mailbox full | loss latched despite failure |
| M13 | Owner sees Wi-Fi loss before queued event | stop/drain, new admission blocked |
| M14 | Both mock proofs after drain | publish DROPPED, never replayed |
| M15 | Fault without ticket | sticky global quarantine |
| M16 | Wrong event kind or missing ticket | sticky fault |
| M17 | Stale ticket | STALE; active ticket unaffected |
| M18 | Wrong owner/serial/epoch | STALE, no wrong-worker witness |
| M19 | Live DEADLINE event | quarantine; no retry |
| M20 | Stale DEADLINE event | STALE |
| M21 | Worker proof PENDING | WAIT, no auto-ack |
| M22 | Worker proof FAILED | quarantine |
| M23 | QUIESCED before JOINED | BLOCKED; no release |
| M24 | Owner start after sticky loss | BLOCKED, no job |
| M25 | Owner run after sticky loss | no backend call; quarantine |
| M26 | Owner publish with sticky overflow | forbidden, quarantine |
| M27 | Failure during receive/post processing | sticky fault; quarantine |
| M28 | N task producers use same bounded fake mailbox concurrently | no duplicate/lost events in controlled nonfull schedule |
| M29 | Fake queue full across multiple producers | at least one send fails; sticky overflow |
| M30 | SDK FreeRTOS wrapper create/static storage | exact API, no task creation |
| M31 | SDK wrapper send/receive statuses | zero-timeout only, returns mapped failure |
| M32 | SDK wrapper invalid/uninitialized handle | INVALID/FAULT, no SDK call |
| M33 | SDK FreeRTOS source compiled with actual headers | ESP-IDF v5.5.6 Xtensa compile/link PASS or explicit failure |
| M34 | Sanitizer/Clang analyzer/symbol audit | PASS or explicit failure |
| M35 | NP-01..04 + TGCM/S3 regressions | PASS or report discrepancy |
| M36 | Diagnostic S3 build separate | PASS or report discrepancy; no NP05 integration |

Positive M06/M14/M28 is only host behavior, not proof of TLS, callback
lifetime or safety on multiple ESP32 cores. After freeze, add review-only
tests if needed. Do not change this oracle merely to obtain a PASS.
