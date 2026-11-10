# NP-05 independent compile-only IDF target

Compiles NP-05 MPSC adapter against real ESP-IDF v5.5.6 FreeRTOS
queue APIs and existing NP-01..NP-04. `app_main` is inert.

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np05/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

Never flash. No tasks or network operations execute in this target.
