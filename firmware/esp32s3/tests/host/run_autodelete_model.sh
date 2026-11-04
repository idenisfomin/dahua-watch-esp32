#!/bin/sh
# S3-AD1 pure host test. No device, network, credentials, or RPC calls.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-ad1-host-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
FLAGS="-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer"
"$CC" $FLAGS -I"$ROOT/main" \
 "$ROOT/main/s3_autodelete_model.c" \
 "$ROOT/tests/host/test_autodelete_model.c" \
 -o "$OUT/run"
"$OUT/run"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pedantic \
 -I"$ROOT/main" "$ROOT/main/s3_autodelete_model.c" -o "$OUT/analyzer.plist"
echo AD1_HOST_ASAN_UBSAN_ANALYZER_PASS
