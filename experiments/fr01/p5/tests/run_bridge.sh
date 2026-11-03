#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p5-bridge-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
if [ "$(printenv P5_TSAN 2>/dev/null || true)" = 1 ]; then FLAGS="-fsanitize=thread"; fi
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 -pthread $FLAGS \
 -I"$ROOT/tests/stubs" \
 "$ROOT/rtos_bridge.c" "$ROOT/owner.c" "$ROOT/../p4/coordinator.c" \
 "$ROOT/../p3/freshness.c" "$ROOT/../p2/drain.c" \
 "$ROOT/tests/stubs/queue_mock.c" "$ROOT/tests/test_bridge.c" \
 -o "$OUT/test"
"$OUT/test"
clang --analyze -std=c11 -I"$ROOT/tests/stubs" \
 "$ROOT/rtos_bridge.c" -o "$OUT/bridge.plist"
echo P5_BRIDGE_ANALYZER_PASS
