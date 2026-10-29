#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-wifi-link-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
SANITIZERS=""
if [ "${WIFI_SM_SANITIZERS:-0}" = "1" ]; then
    SANITIZERS="-fsanitize=address,undefined -fno-omit-frame-pointer"
fi
cc -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic $SANITIZERS \
    -I"$ROOT/main" "$ROOT/main/wifi_link_state.c" \
    "$ROOT/main/wifi_retry.c" "$ROOT/tests/host/test_wifi_link_state.c" \
    -o "$OUT/check"
"$OUT/check"
