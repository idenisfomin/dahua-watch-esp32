#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/dahua-s3-account-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" \
  "$ROOT/main/s3_account_monitor.c" "$ROOT/tests/host/test_account_monitor.c" \
  -o "$OUT/test"
"$OUT/test"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" \
  "$ROOT/main/s3_account_monitor.c" "$ROOT/tests/host/test_account_monitor_matrix.c" \
  -o "$OUT/matrix"
"$OUT/matrix"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
  -I"$ROOT/main" "$ROOT/main/s3_account_monitor.c" -o "$OUT/monitor.plist"
echo 'S3_ACCOUNT_MONITOR_CLANG_ANALYZER_PASS'
