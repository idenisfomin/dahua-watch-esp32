#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n2b2-aead-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
OPENSSL=/usr/local/opt/openssl@3
FLAGS="-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic"
"$CC" $FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$OPENSSL/include" -I"$ROOT/main" \
  "$ROOT/main/s3_n2b1_codec.c" "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/main/s3_n2b2_envelope.c" "$ROOT/main/s3_n2b2_tx.c" \
  "$ROOT/tests/host/test_n2b2_aead_tx.c" \
  -L"$OPENSSL/lib" -Wl,-rpath,"$OPENSSL/lib" -lcrypto -o "$OUT/n2b2"
"$OUT/n2b2"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -I"$ROOT/main" \
  "$ROOT/main/s3_n2b2_envelope.c" -o "$OUT/envelope.plist"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -I"$ROOT/main" \
  "$ROOT/main/s3_n2b2_tx.c" -o "$OUT/tx.plist"
echo "S3_N2B2_HOST_AESGCM_ASAN_UBSAN_ANALYZER_PASS"
