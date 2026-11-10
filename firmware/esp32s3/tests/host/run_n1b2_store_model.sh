#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n1b2-model-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
FLAGS="-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic"
"$CC" $FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"$ROOT/main" "$ROOT/main/s3_n1b_security_gate.c" \
    "$ROOT/main/s3_n1b2_store_model.c" \
    "$ROOT/tests/host/test_n1b2_store_model.c" -o "$OUT/n1b2"
"$OUT/n1b2"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -I"$ROOT/main" "$ROOT/main/s3_n1b2_store_model.c" -o "$OUT/n1b2.plist"
echo "S3_N1B2_HOST_MODEL_AND_ANALYZER_PASS"
