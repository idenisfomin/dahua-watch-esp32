# NP-09 isolated HIL preflight, build-only until explicit authorization

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np09/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

`CONFIG_NP09_HIL_AUTORUN` defaults to `n`: `app_main` does
nothing. Do **not** flash this image without separate approval.

The compiled candidate `np09_hil_run()` uses only a private synthetic
event base; it is not connected to Wi-Fi, Dahua, Telegram, NVS, OTA or
TLS. The alternate opt-in configuration is reserved for later
HIL on a dedicated isolated board after prior hardware approval,
recovery planning, independent firmware review and device identity check.

This project may use an SDK default flash-size different from a
physical ESP32-S3-N16R8. NEVER flash without checking the exact
target partition, flash size, board identity and rollback plan.

Log parser (for a later, independently captured serial transcript):
```sh
python3 experiments/np09/validate_transcript.py CAPTURE.txt
```
Even a positive parser result only means transcript schema passed;
it **cannot** establish that capture came from real hardware.
