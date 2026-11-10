# NP-04 independent compile-only ESP-IDF v5.5.6 target

The target includes NP-01/NP-02/NP-03 + NP-04 source with real Espressif
headers and Xtensa toolchain, but app_main performs no action.

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np04/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

DO NOT FLASH. Successful build cannot prove C11 atomic correctness on
actual hardware, scheduling, ISR safety, real task join or TCP/TLS cleanup.
