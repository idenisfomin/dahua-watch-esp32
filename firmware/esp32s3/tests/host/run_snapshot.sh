#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/dahua-snapshot-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
    -I"$ROOT/main" -I"$SDK/components/json/cJSON" \
    -c "$ROOT/main/dahua_snapshot.c" -o "$OUT/snapshot.o"
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
    -I"$ROOT/main" -c "$ROOT/tests/host/test_snapshot.c" -o "$OUT/test.o"
cc -std=c11 -O2 -I"$SDK/components/json/cJSON" \
    -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/cJSON.o"
cc "$OUT/snapshot.o" "$OUT/test.o" "$OUT/cJSON.o" -lm -o "$OUT/test"
"$OUT/test"
