#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/t202-probe-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM

# Native macOS only; never run live or talk to a DVR.
CC=${CC:-clang}
FLAGS="-std=c11 -D_DARWIN_C_SOURCE -DDAHUA_NATIVE_TEST -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic"
"$CC" $FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/firmware/esp32s3/main" -I"$SDK/components/json/cJSON" \
 "$ROOT/tools/t202_readonly_probe.c" \
 "$ROOT/firmware/esp32s3/main/dahua_rpc2_client.c" \
 "$ROOT/firmware/esp32s3/main/dahua_default_auth.c" \
 "$ROOT/firmware/esp32s3/main/dahua_snapshot.c" \
 "$SDK/components/json/cJSON/cJSON.c" -lcurl -lm -o "$OUT/probe"

${PYTHON:-/usr/bin/python3} "$ROOT/tools/test_t202_readonly_probe.py" "$OUT/probe"

"$CC" --analyze $FLAGS -I"$ROOT/firmware/esp32s3/main" \
 -I"$SDK/components/json/cJSON" \
 "$ROOT/tools/t202_readonly_probe.c" -o "$OUT/probe.plist"
echo T202_READONLY_MAC_HTTPS_PREFLIGHT_ASAN_UBSAN_ANALYZER_PASS
