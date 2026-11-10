# FR-01/P4 — compositional coordinator oracle (2026-11-03)

Defined before P4 coordinator implementation. Host-only serialized-owner
contract; all proof Booleans and association/IP prechecks are UNTRUSTED
adapter assumptions in real-world terms. Does NOT grant transport access.

## Assumptions

One serialized owner invokes ALL P4 public methods (including tick, hint,
admission, completion and cancel), with a monotonic uint64_t millisecond clock.
Zero-initialize coordinator once; no concurrent mutation of P2/P3 fields.
proof_ok/challenge_ok are future adapter results; neither network
authentication nor cancellation is implemented here. completion.success
requires real adapter to have retired every resource (NOT tested here).
Physical Wi-Fi loss may occur without a callback; checking a live STA/IP
snapshot narrows but does not eliminate the TOCTOU or hostile LAN risk.

## Required outcomes, independent of implementation

1. After init: P3 OFFLINE, P2 CLOSED; no admission.
2. Positive GOT_IP/CONNECTED, or AP+IP precheck alone: no open.
3. One current probe ticket with verified model proof may open P2,
   only if drain CLOSED/DRAINED and zero active operations.
4. No second probe/admission may reuse stale epoch/serial; max 8
   concurrent admissions under the P2 model.
5. Before any admission/tick/completion at time >= proof deadline,
   synchronize expiry and revoke P2 before admission: rejects new work.
6. On expiry with outstanding ticket: P2 DRAINING, cancellation intent
   can be enumerated once per active ticket. Old/stale/duplicate
   completions cannot retire a different active slot.
7. After verified completions of ALL outstanding work, P2 DRAINED;
   second software connection attempt and model proof can succeed
   WITHOUT reboot. No reuse of previous ticket.
8. WIFI DISCONNECTED/LOST_IP before admission immediately revokes;
   late GOT_IP cannot reopen.
9. Live precheck false (AP or UP/nonzero-IP) at admission revokes,
   even when no loss callback is delivered. Recheck is model input.
10. QUEUE_FAULT/STOPPED or clock regression leads to sticky P3
    QUARANTINED; no re-opening even after P2 drain reaches DRAINED.
11. Drain cleanup failure or deadline leads sticky P2 BLOCKED and
    P3 QUARANTINED. No timer or reinitialization bypass.
12. Overflow and ticket exhaustion fail closed. No post-expiry permit.
13. Negative scenario MUST BE DOCUMENTED: silent physical loss plus
    falsely positive snapshots until lease expiry cannot be reliably
    detected by this model; even true fresh prechecks are TOCTOU.
14. Repeated event-order permutations do not violate model invariant:
    P2 D_OPEN => P3 P3_PROVEN, no QUARANTINED state may authorize
    admission, no active count above 8.
15. P4 source/ELF symbols appear only in isolated FR01 compile target.
    Existing firmware/esp32s3 and diagnostic targets remain unchanged.

Explicit non-goals: calling esp_wifi_connect(), removing connect_used,
actual FreeRTOS synchronization, TLS, Dahua, Telegram, live sockets,
real cancellations, HIL or opening the real transport gate.

## Status discipline

PASS in a model is not a proof of SDK event causal provenance,
authenticated application transport, bounded cancellation, or
no-reboot Wi-Fi recovery on ESP32-S3. Mark all of these NOT RUN/BLOCKED.
