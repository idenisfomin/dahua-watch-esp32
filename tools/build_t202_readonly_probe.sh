#!/bin/sh
# Build ONLY. Does not connect, prompt, flash or alter Dahua.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
TARGET="$ROOT/build/t202-readonly-probe"
mkdir -p "$ROOT/build"
umask 077
OUT=$(mktemp "$ROOT/build/t202-readonly-probe.XXXXXX")
trap 'rm -f "$OUT"' EXIT HUP INT TERM
${CC:-clang} -std=c11 -D_DARWIN_C_SOURCE -DDAHUA_NATIVE_TEST \
  -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic \
  -I"$ROOT/firmware/esp32s3/main" -I"$SDK/components/json/cJSON" \
  "$ROOT/tools/t202_readonly_probe.c" \
  "$ROOT/firmware/esp32s3/main/dahua_rpc2_client.c" \
  "$ROOT/firmware/esp32s3/main/dahua_default_auth.c" \
  "$ROOT/firmware/esp32s3/main/dahua_snapshot.c" \
  "$SDK/components/json/cJSON/cJSON.c" -lcurl -lm -o "$OUT"
chmod 700 "$OUT"
mv -f "$OUT" "$TARGET"
echo "BUILT_LOCAL_ONLY: build/t202-readonly-probe"
"$TARGET" --dry-run
