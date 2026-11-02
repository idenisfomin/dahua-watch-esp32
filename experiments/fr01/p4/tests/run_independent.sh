#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p4-review-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
COMMON="$ROOT/coordinator.c $ROOT/../p2/drain.c $ROOT/../p3/freshness.c"
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 $COMMON "$ROOT/tests/independent_checks.c" -o "$OUT/enumerate"
"$OUT/enumerate"
clang --analyze -std=c11 "$ROOT/tests/independent_checks.c" \
 -o "$OUT/independent.plist"
FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
if [ "$(printenv P4_TSAN 2>/dev/null || true)" = 1 ]; then FLAGS="-fsanitize=thread"; fi
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 -pthread $FLAGS \
 $COMMON "$ROOT/tests/test_serial_threads.c" -o "$OUT/threads"
"$OUT/threads"
echo P4_INDEPENDENT_ANALYZER_PASS
