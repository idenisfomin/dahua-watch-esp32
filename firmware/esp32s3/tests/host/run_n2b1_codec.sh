#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n2b1-codec-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=clang
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/main" \
 "$ROOT/main/s3_n2b1_codec.c" "$ROOT/main/s3_n2_checkpoint.c" \
 "$ROOT/main/s3_account_monitor.c" "$ROOT/main/s3_alert_outbox.c" \
 "$ROOT/tests/host/test_n2b1_codec.c" -o "$OUT/codec"
"$OUT/codec"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
 -I"$ROOT/main" "$ROOT/main/s3_n2b1_codec.c" -o "$OUT/codec.plist"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
 -I"$ROOT/main" "$ROOT/main/s3_alert_outbox.c" -o "$OUT/outbox.plist"
echo "S3_N2B1_ANALYZER_PASS"
