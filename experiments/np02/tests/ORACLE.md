# NP-02 independent test oracle — frozen BEFORE implementation

All ticket/evidence inputs are simulated, never derived from a real SDK handle.
One serialized owner. A positive status is not proof of ESP-IDF cleanup.

| ID | Given / stimulus | Expected |
| --- | --- | --- |
| E01 | Zero-init gate with initialized NP-01 | OK; no active gate slots |
| E02 | Reinitialize live gate | BLOCKED; no state reset |
| E03 | Null gate/owner or uninitialized owner | INVALID |
| E04 | Attach ticket not admitted by NP-01 | STALE/BLOCKED; zero slots |
| E05 | Admit+attach a live ticket | OK; attached count=1 |
| E06 | Attach same live ticket twice | REJECT; existing slot unchanged |
| E07 | Eight tickets attached; ninth attachment | Capacity bounded to 8; no overwrite |
| E08 | Ordered IO_RETURN success, close, cleanup, worker, callbacks | Publish ACCEPTED, NP-01 active=0 |
| E09 | Publish before all evidence | WAIT; NP-01 ticket remains live |
| E10 | Wi-Fi loss with live ticket | DRAINING; new operations blocked |
| E11 | Cancellation intent and dispatch OK only | No retirement or epoch reopen |
| E12 | Cancellation dispatch fails | Sticky QUARANTINED |
| E13 | Finish full evidence in DRAINING | Publish DROPPED; OFFLINE; epoch may increment on verified reopen |
| E14 | Late callback for retired ticket, slot reused/new epoch | STALE; new ticket untouched |
| E15 | Ticket with altered owner or serial | STALE; current slot unchanged |
| E16 | Ambiguous IO_RETURN | QUARANTINED despite later stages |
| E17 | CLOSE failure | QUARANTINED; publish prohibited |
| E18 | CLEANUP failure | QUARANTINED; publish prohibited |
| E19 | WORKER_EXITED failure | QUARANTINED |
| E20 | CALLBACKS_QUIESCED failure | QUARANTINED |
| E21 | Any out-of-order stage | QUARANTINED |
| E22 | Duplicate stage on live ticket | QUARANTINED |
| E23 | Explicit deadline for live ticket | QUARANTINED; no retries |
| E24 | Deadline for stale ticket | STALE; active ticket unchanged |
| E25 | Witness error on live ticket | QUARANTINED |
| E26 | Attempt reset after quarantine | BLOCKED; no new epoch |
| E27 | Missing gate attach at cancellation | QUARANTINED (cannot prove drain) |
| E28 | Invalid stage or invalid outcome value | QUARANTINED for live ticket |
| E29 | No live operations when link lost | OFFLINE immediately; no cancel ticket |
| E30 | Known no-effect after full evidence | Publish ACCEPTED; no retry triggered |
| E31 | Stale completion while another operation live | STALE, does not release active slot |
| E32 | Host linker/symbol audit | No SDK, malloc, sockets, network, FreeRTOS calls |

E16–E28 are required negative tests. The oracle must not be changed merely to get a green test result. Extra review tests may be appended and labeled separately. Passing host tests is not HIL, real cleanup or production admission.
