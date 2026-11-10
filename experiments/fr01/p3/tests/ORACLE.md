# P3 oracle — written before implementation

Assumption: one serialized owner, zero-initialized state and monotonic
milliseconds. This oracle does not confer TLS or Wi-Fi device guarantees.

1. Start attempt: positive CONNECTED and GOT_IP hints NEVER validate.
2. Association=true, live IPv4=false: no probe. Opposite: no probe.
3. Both checks true: one probe ticket, second concurrent probe denied.
4. Matching current ticket + authenticated=true + challenge=true before
   10s deadline: only model PROVEN; no actual transport gate opens.
5. Wrong serial/epoch, duplicate result, auth failure or challenge
   mismatch: not PROVEN; failures revert to OFFLINE or QUARANTINED.
6. Loss after probe start: invalidate current ticket. Late completion
   cannot resurrect; late GOT_IP after loss does nothing.
7. Start attempt2 after loss: old attempt1 ticket cannot validate.
8. Delayed old LOST after attempt2 validation revokes (safety wins).
9. Probe result at exact deadline is rejected. Clock rollback
   permanently quarantines; loss cannot reset QUARANTINED.
10. Successful proof expires after 15s; no indefinite proof lease.
11. Positive hints never authorize old socket completion; no socket
    abstraction is implemented in P3; future adapter must own tickets.
12. Exhausted epoch/probe IDs and overflowed deadline fail closed.
13. Stress model: all generated event permutations preserve
    P3-01 through P3-07. Counts do not demonstrate physical liveness.
14. Existing production/diagnostic/C3 source and compilation graph
    must remain untouched. No device writes or reset.

FAIL expected in naive snapshot-only approach:
old GOT_IP + current nonzero IP -> naive validated=true. P3 must not.
