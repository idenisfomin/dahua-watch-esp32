#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-https-test-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -pedantic \
    -I"$ROOT/main" -I"$ROOT/tests/host/http_stubs" \
    "$ROOT/main/dahua_rpc2_https.c" "$ROOT/tests/host/test_https_adapter.c" \
    -o "$OUT/test"
"$OUT/test"
