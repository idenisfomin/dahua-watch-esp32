# FR-01/P4 — offline owner coordinator design, pre-implementation

Date: 2026-11-03; branch lab/fr01-p4-coordinator-offline.

## Requirement and alternatives

PRD FR-01 requires restoring Wi-Fi without reboot. P3's host model
checks one time-bounded proof; P2's drain independently admits operations.
P3 lease timeout alone DOES NOT revoke P2, leaving a dangerous window
unless a coordinator serializes both. Production wifi_sta_service.c
has a deliberate connect_used guard; no change is allowed here.

A. Expose raw P2/P3 to callers and require manual d_revoke.
   REJECT: code review identified omission risk; existing composition
   test explicitly calls revoke separately after expiry.
B. Combine P2 and P3 in a small single-owner host coordinator,
   with one entry point for admission, hints, tick, completion and
   cancel. CHOSEN for P4 offline; testable and leaves SDK untouched.
C. Put an atomic cross-task gate around independent calls.
   DEFER: atomic gate alone does not own FreeRTOS admission and sockets.

## State ownership

P4 wraps P3 and P2. Each P4 operation synchronizes model time first:
P3 expiry -> revoke P2 if OPEN; P2 drain deadline -> P3 QUARANTINED;
and P3 QUARANTINED or raw P2 BLOCKED blocks any further admission.

Only P4 can request an open based on a matching P3 proof ticket and
P2 CLOSED/DRAINED with no live tickets. P4 admission checks owner time
and two live network precheck inputs, which are only mock Booleans until
a real SDK adapter exists. A failed precheck revokes the proof and P2.
A fatal hint can preserve DRAINING to permit cancellation intents;
a cleanup failure can force sticky D_BLOCKED.

## Proof limitations and risks

An in-flight socket can continue past a model deadline because the
host model cannot interrupt real I/O. Proper FreeRTOS serialization,
prompt processing of callbacks/timers and actual abort/retirement remain
undemonstrated. A successful TLS handshake authenticates one peer for
one session and does NOT establish the origin of a public GOT_IP event.
A silent AP loss with missed callback and cached prechecks can preserve
an unexpired P3 proof; even true fresh prechecks may become stale before
an operation. The offline coordinator is not production-authoritative.

## Acceptance for this stage only

Pre-implementation oracle, red/green tests, ASan/UBSan, negative and
randomized event orderings, compile-only ESP-IDF build, graph/ELF isolation
and independent review. No physical device, Flash, NVS, Wi-Fi, TLS,
Dahua or Telegram access.
