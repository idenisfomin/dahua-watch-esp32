# NP-06 isolated ESP-IDF v5.5.6 compile/link target

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np06/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

This inert `app_main` never calls `np06_sdk_worker_create`.
The presence of task-creation symbols is **only compiler/linker API
verification**. No task join, actual callback unregistration,
HTTP/TLS cleanup, network I/O or hardware test is performed. NEVER FLASH.
