# NP-08 isolated ESP-IDF 5.5.6 API compile target

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np08/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

`app_main` is inert. Build checks only real esp_event API signatures.
No SDK event loop actually ran on the ESP32. Never flash this image.
