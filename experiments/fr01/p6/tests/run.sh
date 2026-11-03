#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p6-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -pthread \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/../p5/tests/stubs" \
 "$ROOT/lifecycle.c" "$ROOT/../p5/rtos_bridge.c" \
 "$ROOT/../p5/owner.c" "$ROOT/../p4/coordinator.c" \
 "$ROOT/../p3/freshness.c" "$ROOT/../p2/drain.c" \
 "$ROOT/../p5/tests/stubs/queue_mock.c" "$ROOT/tests/test_lifecycle.c" \
 -o "$OUT/test"
"$OUT/test"
clang --analyze -std=c11 -I"$ROOT/../p5/tests/stubs" \
 "$ROOT/lifecycle.c" -o "$OUT/lifecycle.plist"
echo P6_CLANG_ANALYZER_PASS
