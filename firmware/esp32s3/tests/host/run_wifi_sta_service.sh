#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-wifi-sta-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
SANITIZER=""
if [ "${WIFI_STA_SANITIZERS:-0}" = "1" ]; then
    SANITIZER="-fsanitize=address,undefined -fno-omit-frame-pointer"
fi
cc -std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -pedantic $SANITIZER \
    -I"$ROOT/main" -I"$ROOT/tests/host/wifi_stubs" \
    "$ROOT/main/wifi_sta_service.c" "$ROOT/main/wifi_link_state.c" \
    "$ROOT/main/wifi_retry.c" "$ROOT/tests/host/test_wifi_sta_service.c" \
    -o "$OUT/test"
"$OUT/test"
for scenario in init 0 1 2 3 4 5 6; do
    "$OUT/test" "$scenario"
done
