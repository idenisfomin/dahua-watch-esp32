# NP-06 independent negative oracle — frozen before implementation

All evidence in positive tests comes from **host-controlled mocks**.
A parked worker task is **not** a FreeRTOS exit/join.

| ID | Stimulus | Expected |
| --- | --- | --- |
| W01 | Zero-init session | INIT OK, EMPTY |
| W02 | Null/uninitialized arguments | INVALID, no transition |
| W03 | Reinitialization | BLOCKED; state not reset |
| W04 | Bind valid exact ticket + bounded timeout | BOUND |
| W05 | Zero ticket or timeout too large/zero | INVALID; no start |
| W06 | Duplicate bind | BLOCKED, ticket unchanged |
| W07 | Worker begin exact ticket | ACTIVE once |
| W08 | Duplicate worker begin | REJECT, no second execution |
| W09 | Stale owner/serial/epoch on begin | STALE, active unchanged |
| W10 | Callback enter before stop | OK and count increments |
| W11 | Callback leave once | OK and count decrements |
| W12 | Callback leave without enter | QUARANTINED |
| W13 | Worker PARKED without ACTIVE | QUARANTINED |
| W14 | Callback enter after STOP | BLOCKED, count unchanged |
| W15 | STOP while callback active | Count retained, no new enters |
| W16 | Worker parked + STOP but callback active | WAIT, no release |
| W17 | Worker parked + STOP + 0 callbacks but platform pending | WAIT |
| W18 | One platform probe VERIFIED, other PENDING | WAIT |
| W19 | Both probes VERIFIED and all gates closed | ELIGIBLE (host model only) |
| W20 | Probe FAILED/invalid | QUARANTINED, no eligibility |
| W21 | STOP before worker begin | BEGIN blocked, no work |
| W22 | Deadline not elapsed | WAIT, no stop |
| W23 | Deadline reached | QUARANTINED, no forced delete |
| W24 | Tick wrap-around before/after threshold | Correct unsigned duration |
| W25 | Late PARKED or callback after deadline | No quarantine release |
| W26 | Wrong ticket on stop, parked, callback leave | STALE; current untouched |
| W27 | Attempt rebind after ELIGIBLE | BLOCKED; no slot reuse |
| W28 | Duplicate PARKED report | REJECT; state stable |
| W29 | Host pthread callback entry racing STOP | No admitted references after STOP, no unsafe reuse |
| W30 | Stress admission/refcount 30k callbacks | No underflow/overflow or stuck count |
| W31 | SDK task wrapper invalid/null/double create | Rejected without duplicate task |
| W32 | SDK worker notification and task entry use actual static-task APIs | Compile-only; no real network |
| W33 | SDK runtime witness functions | PENDING, never claim true task exit |
| W34 | Independent Xtensa ESP-IDF target compiles/links | PASS or exact failure |
| W35 | Host sanitizers/static/symbol audit | PASS or exact failure |
| W36 | NP-01..05 + TGCM/S3 host regressions | PASS or exact failures |
| W37 | Existing S3 diagnostic build | PASS or exact failure; NP06 not wired |

Any security-review additions after this oracle are supplemental, not a
rewrite to make existing tests pass. Completion message/notification alone
must NEVER be sufficient to call `np03_worker_joined(true)`.
