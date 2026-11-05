# NP-01 — verification and security review, 2026-11-05

## Source of truth and provenance

- Requested baseline: `lab/np00-np02-host-20261105` at `0aa43a3`; neither existed in checked local Git objects/branch list or advertised remote NP heads.
- Actual initial Mac repository: clean `lab/s3-tgcm10-receipt-contract-offline-20261105`, `6264e6e`. An isolated branch `lab/np01-host-tcp-owner-from-6264e6e-20261105` was created. **No claim of NP-01.1 ancestry.**
- Independent design/oracle committed *before* implementation: `5f13e7a`. Initial model/tests: `d1cbcf0`. Security-review hardening: `d39c4ce`.
- ESP-IDF installed on Mac: v5.5.6, Git `880a203a`, Xtensa GCC `esp-14.2.0_20260121`; Apple clang 15.0.0.
- Code under `experiments/np01/` only. Existing ESP-IDF S3 project, `app_main`, config, Dahua/Telegram adapters, C3 and physical hardware unchanged.

## Test evidence (commands executed on user's Mac)

| Check | Actual command / result | Meaning |
| --- | --- | --- |
| NP-01 original frozen oracle | `sh experiments/np01/tests/run.sh` — N01–N29 PASS; N30 PASS | 29 C host scenarios, Clang static analysis and source-object no-SDK/network/heap audit |
| Review supplements | same runner — S01/S02/S03 PASS | Reinit blocked during DRAINING and QUARANTINED, second boot init blocked; null init rejected |
| ASan/UBSan | same runner, `-fsanitize=address,undefined` — exit 0 after fix | No sanitizer failure in tested host paths |
| TGCM5–10 unit suite | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` — 212 tests, OK, exit 0 | Existing synthetic security models |
| FR-01/P5 | `sh experiments/fr01/p5/tests/run.sh` — exit 0; stress 30000 cycles, oracle PASS and clang analyzer PASS | Existing Wi-Fi owner mock regression |
| S3 offline host regression | `python3 tools/s3_autopilot.py --skip-build` — 30/30 PASS, exit 0 (initial run) | Includes FR-01/P6, HTTPS adapter host tests, Wi-Fi model and S3 security model suites |
| Baseline S3 diagnostic build | With IDF v5.5.6 exported: `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 build size` — exit 0 | **Existing diagnostic app only**, NP-01 not linked |
| NP-01 cross-compile | `xtensa-esp-elf-gcc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -c experiments/np01/transport_owner.c -o /tmp/dg-np01-transport-owner-esp32s3-20261105.o` — exit 0 after security-review change | Syntax/ABI-compatible source compilation, no firmware integration |
| Git working tree | `git status --porcelain` checked at checkpoints | No changes to tracked production firmware; final clean check after docs commit |

Baseline S3 image: `0x31fb0` bytes (204720); `idf.py size` reports 204601 bytes and 59843 bytes DIRAM. The model is **not** contained in this image.

First S3 autopilot report: `build/s3-autopilot/report-20261105T190029Z-17648.json` (ignored build output). A second post-review offline run also completed: **30/30 PASS, exit 0**, report `build/s3-autopilot/report-20261105T190550Z-20588.json`. Both reports are ignored build outputs; neither proves hardware or transport behavior.

## Security review (scope: host lifecycle model)

1. **Found and corrected during review:** `tp_init()` originally reset live/QUARANTINED state when called twice. It now rejects duplicate initialization and requires zero-initialized boot-time storage; supplementary tests S01–S03 verify the intended barrier. After adopting the new contract, UBSan caught an uninitialized host test fixture; fixture initialization was corrected and the full test suite subsequently passed. Original frozen N01–N30 expectations were not weakened.
2. The `verified_ready` argument is a **caller-supplied assertion**, not an authenticated certificate/hostname/IP/epoch proof. No model can open real TLS sessions.
3. `retired=true` is a **caller-supplied assertion**, not verified shutdown of socket, TLS context, HTTP client, other threads or callbacks. Do not integrate until verified close/cleanup/producer quiescence is implemented and independently tested.
4. Single owner is assumed; the code has no atomic admission barrier against an asynchronous Wi-Fi-down callback. Queue ordering, sticky overflow and ownership of actual handles are unimplemented.
5. Quarantine is sticky while owner memory is retained; arbitrary writes, memory zeroing and real device restart bypass this RAM-only protection. No crash-consistent ledger or cross-reset deduplication, durable idempotency, secure key or anti-rollback proof.
6. A cancellation intent does not cancel transport; a completion result in DRAINING is dropped. Missing deadline delivery can leave the model DRAINING indefinitely. Future watchdog/timer and error propagation are mandatory.
7. Outcome `KNOWN_SUCCESS` or `KNOWN_NO_EFFECT` is asserted by the caller. These labels are not authorization to retry destructive operations or proof of Dahua transaction finality. No automatic retry is implemented.
8. The existing ESP-IDF HTTPS adapters discard return values of `esp_http_client_close()` and `esp_http_client_cleanup()`; both return `esp_err_t`, according to the **ESP-IDF v5.5.6 HTTP Client API**: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html . They have NOT been modified. `esp_http_client_cancel_request()` is documented as closing the current socket and opening a new socket with the same context: not a demonstrated full retirement barrier.

## Acceptance / boundaries

- Host-only state and lifetime logic: **PASS for specified synthetic oracle**.
- Real cancel/stop/drain/TCP/TLS/HTTP and actual network epoch proof: **NOT VERIFIED**.
- Real Wi-Fi recovery without reset, concurrency and task shutdown: **NOT VERIFIED**.
- Physical ESP32-S3/HIL, power-loss, heap exhaustion, Telegram/Dahua connectivity: **NOT RUN**.
- Secure Boot, Flash/NVS encryption, anti-rollback, auto-delete: **NOT ENABLED/NOT VERIFIED**.
- **Overall: HOST VERIFIED (model only); HIL NOT RUN; PRODUCTION BLOCKED.**

## Next safe gate

Design a separate serialized platform-executor boundary that owns HTTP handles/worker task and emits independently reviewed `RETIRE_CONFIRMED` only after proven completion. Before any network integration, define failure matrix for cleanup error, timeout while I/O blocks, late callback and queue overflow, and test with fault-injected SDK mocks; then perform physical HIL with explicit permission. No production or Dahua mutations permitted in this phase.
