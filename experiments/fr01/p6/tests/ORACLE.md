# P6 independent oracle — created before implementation

Inputs are model Booleans, not real authenticated Wi-Fi/TLS proof.
Single serialized owner; monotonic owner-observation timestamps.
P6 resource owner is a mock, not a TCP/TLS executor.

1. init: CLOSED, queue ready, no network activity.
2. Step at 0, 100, 200, 450ms: gap max 250ms valid.
   Gap 251ms -> sticky fault before any new intent.
3. Time regression -> fault; later valid time cannot clear.
4. Positive hints cannot open; fake P3 proof only opens model.
5. After successful P5 mock admission a resource is tracked
   using exact P2 epoch/serial/slot. 8 slots maximum.
6. Disconnect -> CANCEL_INTENT, resource stays live
   until exact ticket and explicit release confirmation.
7. Duplicate/stale release cannot retire another live slot.
8. release=false -> P2 BLOCKED/P3 QUARANTINED.
9. No release -> 5s P2 DRAIN deadline BLOCKED.
10. Queue overflow -> fault at next owner poll before CONNECT.
11. SDK compilation proves xTaskCreateStatic/task loop API
    exists; no task is actually run or flashed.
12. P6 compile graph and symbols only in FR01 experimental target.
13. A mutant without >250ms guard MUST be caught.
14. Host-only tests do not prove real scheduler latency, TLS,
    SDK reconnect, cancel, actual hardware or FR-01 completion.
