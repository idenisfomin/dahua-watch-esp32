# NP-07 isolated ESP-IDF API compile-only target

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np07/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

`app_main()` does nothing. Compiling `esp_event_handler_instance_unregister()`
against the real header does not prove a callback is deregistered or
drained on any device. No real HTTP/TLS/free/Flash activity occurs.
NEVER FLASH this target.
