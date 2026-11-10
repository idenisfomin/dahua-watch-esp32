# NP-01 independent expected-results oracle — frozen before code

Host-only; single serialized owner. Test IDs and expected behavior are defined before implementation. `retired=true` below represents a **simulated** positive resource-release assertion, not evidence about a real socket.

| ID | Stimulus | Required result |
| --- | --- | --- |
| N01 | Boot/init | OFFLINE, epoch=0, active=0 |
| N02 | Start operation before activation | BLOCKED, no slot allocated |
| N03 | Activate without independently verified-ready input | BLOCKED, epoch unchanged |
| N04 | Verified activate in OFFLINE | ONLINE, epoch=1 |
| N05 | Start with owner=7 | Nonzero serial, epoch=1, owner=7, active=1 |
| N06 | 8 parallel admissions then 9th | First eight succeed, ninth BLOCKED; count=8 |
| N07 | Wi-Fi loss with live operation | DRAINING; new start blocked immediately |
| N08 | Take cancellation intent | Ticket issued once, operation still live |
| N09 | Verified activate while DRAINING | BLOCKED, epoch unchanged |
| N10 | Matching retirement in DRAINING | Dropped callback; last live -> OFFLINE |
| N11 | Verified new activation after retirement | ONLINE, epoch strictly increases |
| N12 | Late completion from prior epoch with slot reused | STALE; current operation unchanged |
| N13 | Wrong owner/serial callback | STALE; live slot unchanged |
| N14 | Duplicate completion | STALE and no underflow |
| N15 | Cleanup failure/retired=false | Sticky QUARANTINED; cannot reopen |
| N16 | Ambiguous completion despite retired=true | Sticky QUARANTINED |
| N17 | Timeout of live operation | Sticky QUARANTINED |
| N18 | Timeout of old/unknown ticket | STALE; current state unchanged |
| N19 | Cancellation-dispatch failure for live ticket | Sticky QUARANTINED |
| N20 | Successful completion while ONLINE | Accepted, slot retired, active=0 |
| N21 | Known no-effect completion while ONLINE | Accepted if retired=true, no auto-retry |
| N22 | Invalid owner=0 or null ticket | INVALID; no new slot |
| N23 | Loss with zero live operations | OFFLINE immediately, no cancellation |
| N24 | Duplicate link-loss while DRAINING | No new cancel intents and no reopening |
| N25 | Epoch overflow on activate (fault injection) | QUARANTINED rather than wrap |
| N26 | Serial overflow on start (fault injection) | QUARANTINED rather than reuse |
| N27 | Activation with stale callback after drain | STALE cannot change new epoch |
| N28 | Quarantine followed by late retirement | Cannot escape QUARANTINED |
| N29 | Cancel intent alone and link-ready | Does not grant OFFLINE or new epoch |
| N30 | Static code audit/link | Pure C symbols only, no network, SDK, heap calls |

Negative scenarios N15–N19 MUST pass; weakening expectations to make tests green is forbidden. Run ASan/UBSan on Mac and an independent source/symbol check. A passing host suite never means a real TCP/TLS adapter is ready.
