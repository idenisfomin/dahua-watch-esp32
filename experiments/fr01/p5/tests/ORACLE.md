# FR-01/P5 — независимый oracle до реализации

Исходные требования: PRD FR-01/07 и docs/FR01_P5_TECHNICAL_SPEC.md.
В тесте Booleans "proof_ok", "live_ip" — не криптографические доказательства.

1. init => IDLE, P4 CLOSED. POSITIVE hints => STILL CLOSED.
2. request at t0 => CONNECT intent no earlier t1000; second poll no
   duplicate until ACK; no library call in core.
3. ACK success => P4 CONNECTING, not PROVEN; no admission.
4. probe must match ticket, success mock => P4 model OPEN; only then
   P4 model admission allowed; successful model validation resets
   backoff counter.
5. Disconnect => P4 revoke and delayed retry; no queued positive
   hint can resurrect old proof.
6. FAILED ACK => next CONNECT only after 1/2/4/8/16/32/60s
   determined by previous attempt counter (no reboot).
7. outstanding ACK exactly at 2-second deadline => fault; missed
   ACK => sticky fault.
8. queue overflow takes precedence over any queued event and
   transitions P4/P5 to fatal; queued event may not mask error.
9. STOP, invalid hint, clock rollback, retry deadline overflow,
   double init => permanent fault until external reboot (no
   automatic reset executor).
10. DRAIN with live operation emits CANCEL only once per ticket;
    confirmation must come from real owner (test mock). DRAINING
    prohibits reconnect; DRAINED permits scheduled future attempt.
11. P4 drain timeout and failed completion => BLOCKED/FAULT.
12. Delayed completion does not retire other slot, no old session
    automatically resumed by successful reconnect.
13. Test-only FreeRTOS transport wrapper: 16-slot static queue,
    xQueueSend nonblocking and xQueueReceive nonblocking; overflow
    sticky atomic, pump first checks overflow; no callback directly
    changes P4/P5 owner.
14. Compile P5 only in experiment target. No hardware or network
    actions; real FreeRTOS runtime latency NOT tested.
