#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p5-test-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 "$ROOT/owner.c" "$ROOT/../p4/coordinator.c" \
 "$ROOT/../p3/freshness.c" "$ROOT/../p2/drain.c" \
 "$ROOT/tests/test_owner.c" -o "$OUT/test"
"$OUT/test"
clang --analyze -std=c11 "$ROOT/owner.c" -o "$OUT/owner.plist"
echo P5_CLANG_ANALYZER_PASS
