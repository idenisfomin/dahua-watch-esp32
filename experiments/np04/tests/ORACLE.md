# NP-04 frozen acceptance oracle (before code)

All "worker join" and "callback quiescence" outcomes are **synthetic mock
witnesses**, not FreeRTOS proofs. The test must never use real Dahua/Telegram
network or firmware flash.

| ID | Input / negative scenario | Required result |
| --- | --- | --- |
| Q01 | Zero-init bus with initialized idle NP03 | INIT OK; queue empty |
| Q02 | Bad/null dependencies and repeated init | INVALID/BLOCKED; no reset |
| Q03 | Owner admit known-ready one-shot operation | ticket attached in NP01/02/03; no I/O yet |
| Q04 | Basic post FIFO JOINED/QUIESCED | both delivered in order, no duplication |
| Q05 | Worker cleaned + JOINED VERIFIED, QUIESCED VERIFIED | only then owner publish succeeds |
| Q06 | JOINED event alone | publish WAIT, active ticket remains |
| Q07 | QUIESCED before JOINED | no successful publish; order blocked |
| Q08 | JOINED witness PENDING | no evidence; requires new notification |
| Q09 | QUIESCED witness PENDING | no evidence; requires new notification |
| Q10 | JOINED witness FAILED | quarantine |
| Q11 | QUIESCED witness FAILED | quarantine |
| Q12 | Exact stale ticket after prior publication | ignored; new ticket untouched |
| Q13 | Wrong serial/owner/epoch | ignored; active ticket intact |
| Q14 | DEADLINE for live ticket | sticky quarantine; never retry |
| Q15 | DEADLINE for stale ticket | STALE; no impact to live operation |
| Q16 | Full ring and ninth post | FULL; sticky OVERFLOW retained |
| Q17 | Owner processes overflow | quarantine before any queued publication |
| Q18 | WIFI_LOST with queue full | sticky WIFI_LOST set even when ring full |
| Q19 | Owner sees WIFI_LOST before other queue entries | owner enters DRAINING and blocks new admission |
| Q20 | After DRAINING, verified join/quiescence | publish DROPPED; OFFLINE, not replayed |
| Q21 | Producer signals fault without known ticket | global quarantine |
| Q22 | Invalid kind / missing ticket payload | sticky fault; no admission |
| Q23 | Duplicate worker event | no duplicated release / no slot underflow |
| Q24 | Owner start with sticky loss/fault | no new admission / no I/O |
| Q25 | Owner run with sticky loss before execution | no SDK calls; quarantine if in-flight binding |
| Q26 | Owner cannot publish early | WAIT; no release |
| Q27 | Multi-ticket exact routing (max eight) | each ticket remains isolated |
| Q28 | Two consecutive epochs | stale event can't affect a new epoch |
| Q29 | Re-initialization after sticky quarantine | BLOCKED, cannot erase flag |
| Q30 | SPSC producer/consumer pthread overlap | order preserved, no unreported loss within bounded schedule |
| Q31 | Clang/ASan/UBSan + static symbol check | no heap/ESP-IDF/socket/FreeRTOS dependencies in bus core |
| Q32 | Xtensa compile and inert real-IDF link | source compiles, no runtime network invocation |
| Q33 | Regressions NP-01/02/03 + TGCM + S3 | pass individually or report failure and cause |

Important: Positive Q05/Q20 depend on mock return values. They do NOT
prove actual FreeRTOS join, callback quiescence, network disconnection or
safe physical Wi-Fi reconnection. Any post-oracle security additions must
be labeled as supplemental tests, not change original expectations.
