#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n1a-provisioning-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" "$ROOT/main/s3_provisioning_policy.c" \
  "$ROOT/tests/host/test_provisioning_policy.c" -o "$OUT/policy"
"$OUT/policy"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
  -I"$ROOT/main" "$ROOT/main/s3_provisioning_policy.c" \
  -o "$OUT/policy.plist"
echo "N1A_CLANG_ANALYZER_PASS"
