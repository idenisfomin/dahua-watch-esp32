#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/dahua-rpc2-host-XXXXXX)
SANITIZER_FLAGS=""
if [ "${RPC2_TEST_SANITIZERS:-0}" = "1" ]; then
    SANITIZER_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
fi
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CFLAGS="$SANITIZER_FLAGS -std=c11 -D_DARWIN_C_SOURCE -DDAHUA_NATIVE_TEST -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic"
cc $CFLAGS -I"$ROOT/main" -I"$SDK/components/json/cJSON" -c "$ROOT/main/dahua_rpc2_client.c" -o "$OUT/rpc2.o"
cc $CFLAGS -I"$ROOT/main" -c "$ROOT/main/dahua_default_auth.c" -o "$OUT/auth.o"
cc $CFLAGS -I"$ROOT/main" -I"$SDK/components/json/cJSON" -c "$ROOT/main/dahua_snapshot.c" -o "$OUT/snapshot.o"
cc $CFLAGS -I"$ROOT/main" -I"$SDK/components/json/cJSON" -c "$ROOT/tests/host/test_rpc2_client.c" -o "$OUT/test.o"
cc -std=c11 -O1 -g -I"$SDK/components/json/cJSON" -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/cjson.o"
cc $SANITIZER_FLAGS "$OUT/rpc2.o" "$OUT/auth.o" "$OUT/snapshot.o" "$OUT/test.o" "$OUT/cjson.o" -lm -o "$OUT/run"
"$OUT/run"
