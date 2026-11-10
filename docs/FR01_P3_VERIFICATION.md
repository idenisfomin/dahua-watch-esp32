# FR-01/P3 — independent freshness hypothesis: verification report

2026-11-02. Source base commit: 1ae98c185dfa168be93b8508ca4b4f8e8d75245a.
Branch: lab/fr01-p3-fresh-attestation. First commit of this stage
(c76241f) records architecture and test oracle BEFORE model implementation.

## Tested source and threat model

PRD.md requires FR-01 Wi-Fi recovery without reboot. Existing S3
wifi_sta_service.c explicitly prohibits a second connect call.
esp_netif_get_ip_info() returns a cached copy when the interface is down.
The public GOT_IP event has no attempt ID; delayed old events can arrive
during a newer attempt. Previous controller counterexample reproduces
source=UNKNOWN, validated=1 with gate=CLOSED.

P3 is NOT an SDK reconnect implementation. It asks whether the network
can be validated for a specific authenticated outbound application
operation WITHOUT accepting GOT_IP event provenance. It is a possible
different security objective, not a proof of DHCP origin.

## Code created

- experiments/fr01/p3/freshness.{c,h}: serialized host-only owner
  with epochs, probe serials, positive events as hints only, negative
  events as revocations, bounded probe deadline/lease, sticky faults.
- experiments/fr01/p3/tests/{ORACLE.md,test_freshness.c,run.sh}:
  pre-code expectations, ASan/UBSan, randomized model sequences,
  timeouts, late events, stale completions and Clang Analyzer.
- experiments/fr01/p3/tests/test_composition.c: synthetic P3/P2 drain
  owner checks, stale ticket rejection, revoke and lease retirement.
- experiments/fr01/idf/main/{main.c,CMakeLists.txt}: compile P3 with
  experiment-only app, no SDK Wi-Fi, NVS, restart, transport calls.
- experiments/fr01/tests/check_isolation.py: verify only experimental
  compile graph/ELF includes new P3 symbol; production and diagnostic
  targets remain P3-free.

## Executed verifications

1. sh experiments/fr01/p3/tests/run.sh — PASS:
   ASan/UBSan; 300000 generated state transitions, bounded negative
   cases, ticket and stale completion checks; synthetic P2 drain
   composition; Clang Analyzer with no reported diagnostics.
2. Independent negative oracle confirms: if physical loss occurs but
   no callback reaches the owner, an unexpired model proof lease stays
   true. P3_SILENT_LOSS_LIMIT_CONFIRMED is an EXPECTED LIMIT, NOT a
   successful network safety property. A lease cannot guarantee that
   the AP is still connected at time of later operation.
3. ESP-IDF v5.5.6 / target ESP32-S3, experimental-only
   idf.py -DIDF_TARGET=esp32s3 reconfigure build size: PASS;
   subsequent idf.py build PASS after compile-check call fix.
   Experimental .bin 193888 bytes, total image 193557 bytes.
   This is a compile-only build. Not flashed.
4. python3 experiments/fr01/tests/check_isolation.py: PASS for
   production, diagnostic and experimental target. Existing .bin
   sizes production 204720 and diagnostic 739152 bytes.
5. Previous P1 counterexample and P2 ledger/drain/independent host
   tests PASS again. Host STA fault tests, STA service and Wi-Fi state
   service regressions PASS with sanitizers; including 20000-event
   Wi-Fi state invariants.
6. Diagnostic runner T201G_TSAN=1 initially FAILED due to missing
   ripgrep utility, not an assertion or runtime failure. Running the
   UNCHANGED diagnostic runner with a temporary /tmp PATH shim that
   translates its two used rg options to grep -qE / grep -E reached
   REAL_CONTROLLER_ALL_PASS. This is an adapted tool environment,
   not a claim the original missing dependency was installed.
7. No production/diagnostic/C3 source changes or hardware actions.

One initial independent isolation check FAILED: the P3 completion
function was garbage-collected from the compile-only ELF because it
was not referenced. The compile-only main now references the actual
function; subsequent link and symbol isolation check PASS. This
was not an error on physical hardware.

## Security review / blockers

- Authentication/challenge and fresh socket creation are external
  Booleans in this host model. A fake true value could produce model
  PROVEN; this is not a real security boundary or production permit.
- Real adapter must enforce CA/hostname verification, challenge
  unpredictability, response binding, connection ownership and
  expiration. Cannot trust caller-supplied flags directly.
- Model owner operations must be serialized with actual FreeRTOS
  admission, timeout, cancellation, DNS/TCP/TLS/RPC session tracking.
  A completion cannot be trusted as successful cleanup without
  evidence from each actual network operation.
- Even with a fresh authenticated probe, later physical link loss
  can happen silently. Snapshot+probe is point-in-time evidence
  of one endpoint, not persistent full network reachability.
- Replaying a late LOST_IP conservatively revokes a valid new proof:
  safety is maintained but false-negative liveness is possible.
- An authenticated Telegram TLS endpoint does not prove Dahua
  accessibility. HTTP-only Dahua cannot be authenticated by transport
  TLS and remains vulnerable to LAN spoofing unless protected by
  independent trust/segmentation.
- P2 30–35 minute per-boot cooldown is not an accepted runtime
  reconnect SLA; no retry policy, event delivery watchdog or
  re-association executor is implemented by P3.
- No independent network-based source ID, DHCP producer barrier
  or proven safe lifecycle reuse has been obtained.
- No actual network proof is present; no gate open or online state
  in any shipped code can be inferred from the model.

## Verdict

OFFLINE MODEL: PASS for declared assumptions.
ESP-IDF COMPILATION: PASS (experimental target only).
PRODUCTION FR-01: BLOCKED / NOT IMPLEMENTED.
HIL, AP loss/rejoin, real SDK, TLS, DVR, Telegram: NOT RUN.

Next: review exact security acceptance criteria for per-operation
freshness vs DHCP provenance; build separate proof-bearing
network adapter contract, explicit session ownership, FreeRTOS
delivery and AP loss/recovery tests on an independent test device.
Do not activate reconnect in the working Dahua Guard image.
