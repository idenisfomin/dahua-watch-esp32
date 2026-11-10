#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
TESTS="$ROOT/tests/host"
OUT=$(mktemp -d /tmp/t104d-host-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
    -I"$TESTS/stubs" -I"$ROOT/main" \
    "$ROOT/main/memory_profile.c" "$TESTS/test_memory_profile.c" \
    -o "$OUT/runner"
"$OUT/runner"
echo "T104D_HOST_TESTS_PASS"
