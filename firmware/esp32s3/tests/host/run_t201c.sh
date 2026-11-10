#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-t201c-lifecycle-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
SANITIZERS=""
if [ "${T201C_SANITIZERS:-0}" = "1" ]; then
    SANITIZERS="-fsanitize=address,undefined -fno-omit-frame-pointer"
fi
cc -std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -pedantic $SANITIZERS \
    -I"$ROOT/main" -I"$ROOT/tests/host/wifi_stubs" \
    "$ROOT/main/wifi_sta_service.c" "$ROOT/main/wifi_link_state.c" \
    "$ROOT/main/wifi_retry.c" "$ROOT/tests/host/test_wifi_sta_service.c" \
    -o "$OUT/t201c"
for scenario in t201c-early t201c-start t201c-dhcp-stopped \
                t201c-dhcp-unready t201c-stop-events t201c-old-netif \
                t201c-aba t201d-dhcp-disconnect t201d-duplicates t201e-disconnect-error; do
    "$OUT/t201c" "$scenario"
done
echo T201C_T201D_OFFLINE_CONTAINMENT_PASS
