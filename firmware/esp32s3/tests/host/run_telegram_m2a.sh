#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/s3-m2a-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
"$CC" -std=c11 -O1 -g -fsanitize=address,undefined \
  -Wno-deprecated-declarations -I"$SDK/components/json/cJSON" \
  -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/cjson.o"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" -I"$SDK/components/json/cJSON" \
  "$ROOT/main/s3_account_monitor.c" "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/tests/host/test_telegram_delivery.c" \
  "$OUT/cjson.o" -lm -o "$OUT/codec"
"$OUT/codec"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" -I"$ROOT/tests/host/tg_http_stubs" \
  -I"$SDK/components/json/cJSON" \
  "$ROOT/main/s3_telegram_https.c" "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_telegram_https.c" \
  "$OUT/cjson.o" -lm -o "$OUT/https"
"$OUT/https"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
  -I"$ROOT/main" -I"$SDK/components/json/cJSON" \
  "$ROOT/main/s3_telegram_delivery.c" -o "$OUT/codec.plist"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
  -I"$ROOT/main" -I"$ROOT/tests/host/tg_http_stubs" \
  "$ROOT/main/s3_telegram_https.c" -o "$OUT/https.plist"
echo "S3_M2A_CLANG_ANALYZER_PASS"

# A future verbose log configuration must FAIL compilation, not leak the
# token embedded by Telegram Bot API in the HTTP request URI.
if "$CC" -std=c11 -DCONFIG_LOG_MAXIMUM_LEVEL=4 \
  -I"$ROOT/main" -I"$ROOT/tests/host/tg_http_stubs" \
  -c "$ROOT/main/s3_telegram_https.c" -o "$OUT/unsafe.o" \
  >"$OUT/unsafe.log" 2>&1; then
  echo "SECURITY REGRESSION: unsafe DEBUG log level compiled" >&2
  exit 1
fi
if ! grep -q 'prohibits ESP-IDF SDK DEBUG' "$OUT/unsafe.log"; then
  echo "Failed for unexpected reason, not the security gate" >&2
  exit 1
fi
echo "S3_M2A_VERBOSE_LOG_BUILD_GUARD_PASS"
