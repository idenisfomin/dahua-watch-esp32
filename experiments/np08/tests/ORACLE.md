# NP-08 independent frozen oracle (before implementation)

All SDK success results from tests are MOCKS. SDK compile does not
prove actual event-loop callback quiescence or task join.

| ID | Scenario | Expected |
| --- | --- | --- |
| L01 | Init zero lifecycle with live NP-06 BOUND | READY |
| L02 | Null/uninitialized/dependency errors | INVALID |
| L03 | Re-init and re-bind | BLOCKED; no reset |
| L04 | Register exact ticket | REGISTERED |
| L05 | Start synthetic dispatch only in REGISTERED | dispatch flag set |
| L06 | Duplicate dispatch/reentrant entry | quarantine |
| L07 | Producer lease acquire and end | count 1 -> 0 |
| L08 | Multiple producers under limit | count accurate |
| L09 | STOP with live lease | WAIT to unregister |
| L10 | New lease after STOP | BLOCKED |
| L11 | Lease underflow | quarantine |
| L12 | Stale ticket on producer/owner | STALE, no mutation |
| L13 | Dispatch failure from SDK | quarantine |
| L14 | POST SDK full/error | sticky quarantine, no ignored drop |
| L15 | STOP while dispatch active | cannot unregister |
| L16 | NP-06 ACTIVE after STOP | cannot unregister |
| L17 | NP-06 PARKED but active callback | WAIT |
| L18 | NP-06 PARKED, stopped, zero refs, zero leases | eligible to unregister |
| L19 | Unregister fails | quarantine, no loop delete |
| L20 | Unregister succeeds from owner only | UNREGISTERED |
| L21 | Delete fails after unregister | quarantine, no free |
| L22 | Delete succeeds | RETIRED |
| L23 | Attempt double deletion/unregister | BLOCKED |
| L24 | Rebind/reinit after retired | BLOCKED |
| L25 | All worker/handler callbacks after STOP blocked | no resource access |
| L26 | ESP-IDF custom no-task loop config | task_name=NULL, bounded queue |
| L27 | SDK register uses exact event base/id/instance | checked |
| L28 | SDK send uses zero timeout, releases lease on error | checked |
| L29 | SDK unregister outside run only | checked |
| L30 | SDK loop delete only after no leases/dispatch | checked |
| L31 | SDK runtime worker/callback witness | PENDING, never VERIFIED |
| L32 | Multi-pthread producer leases vs STOP | no admission after STOP |
| L33 | Held producer lease | refuses teardown until released |
| L34 | Independent failure injection for each SDK stage | fail-closed |
| L35 | Negative source mutations | original tests detect |
| L36 | Sanitizer, static analyzer, forbidden symbol audit | pass or report |
| L37 | Actual ESP-IDF 5.5.6 Xtensa compile/link | pass or report |
| L38 | NP01..07 and TGCM/S3 host regressions | pass or report |
| L39 | Existing S3 diagnostic image build | pass or report |

Post-oracle additions may use R40+, without weakening these criteria.
No HIL, TCP/TLS reclaim, FreeRTOS task-join or production claims.
