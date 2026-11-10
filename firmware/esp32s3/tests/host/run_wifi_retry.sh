#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-wifi-retry-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -I"$ROOT/main" \
    "$ROOT/main/wifi_retry.c" "$ROOT/tests/host/test_wifi_retry.c" -o "$OUT/test"
"$OUT/test"
