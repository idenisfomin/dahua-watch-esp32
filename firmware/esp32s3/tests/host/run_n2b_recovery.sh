#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n2b-recovery-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/main" \
 "$ROOT/main/s3_n2b_recovery.c" \
 "$ROOT/tests/host/test_n2b_recovery.c" -o "$OUT/recovery"
"$OUT/recovery"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
 -I"$ROOT/main" "$ROOT/main/s3_n2b_recovery.c" \
 -o "$OUT/recovery.plist"
echo "S3_N2B0_ANALYZER_PASS"
