# FR-01/P6 isolated task runtime HIL image

ESP-IDF v5.5.6 / ESP32-S3 compile target for measuring the REAL P6
FreeRTOS task. Separate from production and from the compile-only FR01
target. The image contains **NO networking**, DHCP, TLS, RPC, Dahua,
Telegram, persistent storage operations or software restart.

- Fixed task stack 4096 bytes; 100ms period, 250ms sticky gap limit.
- Owner task publishes only atomic diagnostics.
- app_main prints aggregate P6HIL samples (12 seconds), then completes;
  static owner continues waiting (no network) until original image restored.
- HIL on working hardware temporarily suspends all Dahua monitoring.
- Do not leave this image on a working monitoring device.
- Requires a verified offline backup, known partition table and an
  independently tested restore procedure, plus explicit owner authorization.

Build (never flash automatically):

```sh
cd experiments/fr01/p6/hil
export PATH="$HOME/esp/.idf-python311-bin:/usr/local/bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
idf.py -DIDF_TARGET=esp32s3 reconfigure build size
```

No credential information is printed or stored; only safe numerical telemetry.
These metrics validate idle-task scheduling only, not no-reboot Wi-Fi recovery.
