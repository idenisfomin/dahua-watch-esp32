#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n2a-checkpoint-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/main/s3_n2_checkpoint.c" \
  "$ROOT/tests/host/test_n2_checkpoint.c" -o "$OUT/test"
"$OUT/test"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
  -I"$ROOT/main" "$ROOT/main/s3_n2_checkpoint.c" \
  -o "$OUT/n2a.plist"
echo "N2A_CLANG_ANALYZER_PASS"
