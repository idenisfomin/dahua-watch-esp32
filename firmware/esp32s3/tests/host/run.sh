#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
TESTS="$ROOT/tests/host"
OUT=$(mktemp -d /tmp/t104c-host-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CFLAGS="-std=c11 -O2 -Wall -Wextra -Werror -pedantic"
cc $CFLAGS -I"$ROOT/main" "$ROOT/main/psram_patterns.c" \
    "$TESTS/test_patterns.c" -o "$OUT/patterns"
cc $CFLAGS -I"$TESTS/stubs" -I"$ROOT/main" \
    "$ROOT/main/psram_patterns.c" "$ROOT/main/psram_test.c" \
    "$TESTS/test_runner.c" -o "$OUT/runner"
"$OUT/patterns"
"$OUT/runner"
echo "T104C_HOST_TESTS_PASS"
