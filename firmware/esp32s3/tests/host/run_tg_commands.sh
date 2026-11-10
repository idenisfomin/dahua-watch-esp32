#!/bin/sh
# Strict host-only Telegram Bot API getUpdates parser / HTTPS / worker tests.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/s3-tgcm1-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
FLAGS="-std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer"
INCLUDE="-I$ROOT/main -I$SDK/components/json/cJSON"
"$CC" $FLAGS $INCLUDE -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/cjson.o"

"$CC" $FLAGS $INCLUDE "$ROOT/main/s3_tg_commands.c" \
  "$ROOT/tests/host/test_tg_commands.c" "$OUT/cjson.o" \
  -lm -o "$OUT/commands"
"$OUT/commands"

"$CC" $FLAGS $INCLUDE -I"$ROOT/tests/host/tg_http_stubs" \
  "$ROOT/main/s3_tg_updates_https.c" \
  "$ROOT/main/s3_tg_commands.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_updates_https.c" "$OUT/cjson.o" \
  -lm -o "$OUT/updates"
"$OUT/updates"

"$CC" $FLAGS $INCLUDE \
  "$ROOT/main/s3_tg_commands.c" \
  "$ROOT/main/s3_tg_command_worker.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_command_worker.c" "$OUT/cjson.o" \
  -lm -o "$OUT/worker"
"$OUT/worker"

"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INCLUDE "$ROOT/main/s3_tg_commands.c" -o "$OUT/parser.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INCLUDE -I"$ROOT/tests/host/tg_http_stubs" \
  "$ROOT/main/s3_tg_updates_https.c" -o "$OUT/transport.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INCLUDE "$ROOT/main/s3_tg_command_worker.c" -o "$OUT/worker.plist"
echo S3_TGCM1_CLANG_ANALYZER_PASS

if "$CC" -std=c11 -DCONFIG_LOG_MAXIMUM_LEVEL=4 \
    $INCLUDE -I"$ROOT/tests/host/tg_http_stubs" \
    -c "$ROOT/main/s3_tg_updates_https.c" -o "$OUT/unsafe.o" \
    >"$OUT/unsafe.log" 2>&1; then
  echo "SECURITY FAIL: Telegram token URI could be logged at DEBUG" >&2
  exit 1
fi
if ! grep -q 'prohibits ESP-IDF SDK DEBUG' "$OUT/unsafe.log"; then
  echo "Unexpected failure in SDK logging gate" >&2
  exit 1
fi
echo S3_TGCM1_DEBUG_LOG_BUILD_BLOCK_PASS
