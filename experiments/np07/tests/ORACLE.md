# NP-07 — independent preimplementation fault-injection oracle

All positive witnesses are synthetic host assertions, not proof of
FreeRTOS join, actual SDK callback drain, or TCP/TLS teardown.

| ID | Scenario | Expected |
| --- | --- | --- |
| P01 | Zero ledger, unbound NP-06 | Correct EMPTY / invalid inputs |
| P02 | Exact ticket arms initialized NP-06 BOUND | ARM OK |
| P03 | Re-arm/reinitialize or wrong ticket | BLOCKED/STALE; immutable |
| P04 | Synthetic complete NP-03 HTTP call | Single init/perform/classify/close/cleanup |
| P05 | Record explicit success of close and cleanup | Both separate evidence bits set |
| P06 | Cleanup success but close failure | Sticky QUARANTINE; no proof |
| P07 | Cleanup failure after successful close | Sticky QUARANTINE; one cleanup |
| P08 | Perform failure / timeout | Cleanup attempted; no NP03_RUN_OK |
| P09 | Ambiguous application outcome | No known outcome proof; quarantine |
| P10 | Null HTTP init | No close/cleanup of NULL; quarantine |
| P11 | Duplicate init/close/cleanup | Sticky fault; no false release |
| P12 | Cleanup before close / close before init | Quarantine |
| P13 | Return from NP-03 not marked as OK | No positive probe |
| P14 | Worker PARKED without STOP | NP06 owner verify WAIT |
| P15 | Worker PARKED + STOP, missing unregister | WAIT |
| P16 | Unregister success only, missing drain | WAIT |
| P17 | Drain before unregister | Rejected; cannot release |
| P18 | Callback still holding NP06 reference | WAIT even if unregister OK |
| P19 | Fully instrumented mock proof with STOP/PARKED and drain | NP06 RELEASE_CANDIDATE, NOT NP03_WORKER_EXITED |
| P20 | Unregister failure (ESP_FAIL) | Sticky QUARANTINE |
| P21 | Stale epoch/owner/serial in any ledger method | STALE, live ticket intact |
| P22 | Replay old completion after release | BLOCKED; no re-use |
| P23 | Post-STOP late callback | No admission or resource release corruption |
| P24 | Deadline before all evidence | Quarantine, late proof cannot resurrect |
| P25 | Explicit owner fault after success evidence | No positive certificate |
| P26 | SDK unregister wrapper fake ESP_OK | Called once, returns PENDING |
| P27 | SDK unregister fake ESP_FAIL | Quarantine, no callback barrier |
| P28 | SDK invalid base/instance or bad ticket | No SDK call |
| P29 | SDK callback quiescence probe | Always PENDING |
| P30 | 4 pthread callbacks racing STOP with stale/active refs | No release while active; late enters blocked |
| P31 | 30k sequential synthetic registrations/returns | No underflow, memory corruption or double cleanup |
| P32 | Negative mutations remove close, cleanup or drain gate | Original tests reject all |
| P33 | ASan/UBSan, analyzer, forbidden symbol audit | PASS or diagnose |
| P34 | ESP-IDF 5.5.6 real header compile/link (inert app_main) | PASS or diagnose |
| P35 | Regression NP-01..06 + TGCM + S3 Autopilot | PASS or diagnose |
| P36 | Diagnostic original S3 build | PASS or diagnose |

Any additional review tests must be explicitly named R37+ and
recorded separately. Never weaken original oracle for a green run.
