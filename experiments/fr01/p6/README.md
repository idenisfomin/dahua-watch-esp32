# FR-01/P6 — periodic task compilation and mock resource lifecycle

This is strictly an experimental OFFLINE module, not a firmware-ready
network recovery controller. All mock flags and tickets in host tests
are simulated. No GPIO, Wi-Fi, socket, TLS, Dahua or Telegram calls.

- lifecycle.{c,h}: one-owner periodic observation guard (max gap 250ms)
  and 8 ticket-indexed mock resources. Cancel intent DOES NOT release.
- task_adapter.{c,h}: real ESP-IDF xTaskCreateStatic/xTaskDelayUntil
  code, 4096-byte task stack, static TCB, 100ms nominal interval.
  Task returns no true I/O result; unexpected CONNECT/CANCEL results
  force quarantine because there is no network executor.
- tests: host FreeRTOS creation mocks plus ASan/UBSan lifecycle,
  mutation and independent ticket checks.
- Experimental app_main retains the task symbol with a volatile false
  compile guard. It NEVER invokes p6_task_start during normal run.
- No callback unregister or queue deletion implemented: lifetime
  boot-static, production design remains BLOCKED.

Run from repository root:

    sh experiments/fr01/p6/tests/run.sh
    sh experiments/fr01/p6/tests/run_task_mock.sh
    sh experiments/fr01/p6/tests/run_independent.sh

Compile-only target (DO NOT FLASH or run on working board):

    cd experiments/fr01/idf
    export PATH="$HOME/esp/.idf-python311-bin:$PATH"
    . "$HOME/esp/esp-idf-v5.5.6/export.sh"
    export PATH="/usr/local/bin:$PATH"
    idf.py -DIDF_TARGET=esp32s3 reconfigure build size

See docs/FR01_P6_TECHNICAL_SPEC.md and
docs/FR01_P6_VERIFICATION.md. FR-01 remains PARTIAL.

A timed 100ms FreeRTOS delay is NOT a hard real-time guarantee, and
a host-supplied "released=true" is NOT proof that an actual TCP/TLS/RPC
operation terminated or freed all resources.

## Separate experimental hardware HIL (2026-11-03)

The original FR01 compile-only image still DOES NOT start P6 task. A new
independent `hil/` ESP-IDF target runs a real static FreeRTOS owner on
ESP32-S3 **without networking**, reports atomic wake intervals and the
ESP-IDF stack high-watermark in bytes. In one controlled 12-second physical
run, 12 samples/121 wakeups, max gap 100ms and min free stack 3332 bytes
were recorded with no P6 fault samples. After the test, the original factory
application was restored and independently verified against backup.

This proves only the isolated idle scheduler path. It does NOT validate
Wi-Fi reconnect without reboot, real socket cleanup or Dahua monitoring.
See `../../../docs/FR01_P6_HIL_TECHNICAL_SPEC.md` and
`../../../docs/FR01_P6_HIL_VERIFICATION.md`.
