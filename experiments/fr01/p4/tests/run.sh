#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p4-test-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 "$ROOT/coordinator.c" "$ROOT/../p2/drain.c" \
 "$ROOT/../p3/freshness.c" "$ROOT/tests/test_coordinator.c" \
 -o "$OUT/test"
"$OUT/test"
clang --analyze -std=c11 "$ROOT/coordinator.c" -o "$OUT/analysis.plist"
echo P4_CLANG_ANALYZER_PASS
