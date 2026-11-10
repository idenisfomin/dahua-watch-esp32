#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-default-auth-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -D_DARWIN_C_SOURCE -DDAHUA_NATIVE_TEST -O2 \
    -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic \
    -I"$ROOT/main" \
    "$ROOT/main/dahua_default_auth.c" \
    "$ROOT/tests/host/test_default_auth.c" -o "$OUT/test"
"$OUT/test"
