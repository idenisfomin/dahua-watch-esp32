# NP-03 isolated ESP-IDF API compile/link target

`idf.py -DIDF_TARGET=esp32s3 build size` compiles `sdk_http_port.c`
against the actual pinned ESP-IDF 5.5.6 headers and links an inert
`app_main()`. It DOES NOT call the real SDK port or any other code.

From repository root (Mac):

```sh
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
. "$HOME/esp/esp-idf-v5.5.6/export.sh"
cd experiments/np03/idf
idf.py -DIDF_TARGET=esp32s3 build size
```

NEVER `flash`, `erase_flash` or run this experimental image on any device.
Even successful linking proves neither valid TLS nor network cancellation.
