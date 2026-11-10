#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p6-review-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -pthread \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/../p5/tests/stubs" \
 "$ROOT/lifecycle.c" "$ROOT/../p5/rtos_bridge.c" \
 "$ROOT/../p5/owner.c" "$ROOT/../p4/coordinator.c" \
 "$ROOT/../p3/freshness.c" "$ROOT/../p2/drain.c" \
 "$ROOT/../p5/tests/stubs/queue_mock.c" \
 "$ROOT/tests/independent_checks.c" -o "$OUT/checks"
"$OUT/checks"
clang --analyze -std=c11 -I"$ROOT/../p5/tests/stubs" \
 "$ROOT/tests/independent_checks.c" -o "$OUT/review.plist"
echo P6_INDEPENDENT_ANALYZER_PASS
