# NP-03 independent host oracle — frozen BEFORE implementation

All SDK responses are synthetic; no network calls. `perform=0` is not proof of application success. Backend counts/ordering and NP-02 state are asserted before running code.

| ID | Scenario | Expected |
| --- | --- | --- |
| X01 | Zero-initialized executor + initialized NP-02 | INIT OK, active slots zero |
| X02 | Null/uninitialized executor or gate | INVALID, no handle creation |
| X03 | Re-init active executor | BLOCKED, state/tickets unchanged |
| X04 | Bind a valid NP-01+02 live ticket | OK, active slot one |
| X05 | Bind ticket absent from NP-02 | STALE/BLOCKED, no slot allocation |
| X06 | Duplicate bind same ticket | REJECT; no duplicated worker |
| X07 | Eight slots filled, attempt ninth | Capacity cap enforced, no overwrite |
| X08 | Normal SDK init/perform/classify/close/cleanup | Exactly one each in order; NP-02 stops at 3 of 5, publish WAIT |
| X09 | Premature publish or exit proof | No retirement |
| X10 | Verified external worker exit then callback quiescence | Publish ACCEPTED, NP-01 count zero |
| X11 | Full cleanup during DRAINING | Publish DROPPED; only then eligible for new epoch |
| X12 | SDK init returns NULL | No perform/close/cleanup on NULL, owner quarantined |
| X13 | perform returns failure/timeout | Classifier not called, best-effort close+cleanup exactly once, quarantine |
| X14 | perform success but classifier AMBIGUOUS | close+cleanup exactly once, quarantine, no publish |
| X15 | close returns failure | cleanup still called once; quarantined even if cleanup returns 0 |
| X16 | cleanup returns failure | Quarantine, no duplicate cleanup |
| X17 | Duplicate run on same ticket | BLOCKED/REJECT, no extra SDK call |
| X18 | Run after Wi-Fi already lost | No SDK API invoked, QUARANTINED (no drain witness) |
| X19 | Late old ticket completion after new epoch reuse | STALE, new ticket untouched |
| X20 | Wrong owner/serial on run/proof | STALE; valid slot unaffected |
| X21 | Exit proof false | Quarantine |
| X22 | Callback quiescence proof false | Quarantine |
| X23 | Quiescence proof before exit | Rejected/quarantined; never publish |
| X24 | SDK bridge HTTPS config: no URL/HTTP/unsafe CN/absent CA | init rejects; no SDK handle |
| X25 | SDK bridge valid-looking HTTPS config | init called once, still no actual TLS proof |
| X26 | SDK bridge returning HTTP success | Default classifier AMBIGUOUS, never authorizes publish |
| X27 | SDK bridge close/cleanup calls | Exactly matching SDK functions; never cancel/reconnect |
| X28 | Exact ticket from previous epoch | Cannot bind, run, publish or retire current operation |
| X29 | Invalid backend function pointer | Fail-closed, no partial network run |
| X30 | Worker already published, then stale proof | STALE; no underflow or double cleanup |
| X31 | SDK host mock + production bridge cross-compilation | Real ESP-IDF v5.5.6 declarations compile; no firmware integration |
| X32 | Negative runner/sanitizer/static analysis | ASan/UBSan and Clang analyze PASS; no unsolicited socket/Flash/Dahua symbols |

Hard gate: X12–X23/X24–X30 must not be weakened or skipped. A mock pass is not a real SDK lifetime proof. If a security flaw is identified after oracle freeze, add labeled review-only tests; do not alter expected outcomes merely to get PASS.
