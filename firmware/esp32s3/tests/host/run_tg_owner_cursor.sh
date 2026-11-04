#!/bin/sh
# S3-TGCM2: pure offline owner loop, modelled secure NVS and menu.
# No Telegram API, Dahua, serial, Flash, eFuse, Wi-Fi, or device requests.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/s3-tgcm2-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
FLAGS="-std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer"
INC="-I$ROOT/main -I$SDK/components/json/cJSON"
STUB="$ROOT/tests/host/tg_secure_stubs"
"$CC" $FLAGS $INC -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/json.o"

"$CC" $FLAGS $INC \
  "$ROOT/main/s3_tg_owner_loop.c" \
  "$ROOT/main/s3_tg_commands.c" \
  "$ROOT/main/s3_tg_command_worker.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_owner_loop.c" "$OUT/json.o" \
  -lm -o "$OUT/owner"
"$OUT/owner"

"$CC" $FLAGS $INC -I"$STUB" \
  "$ROOT/main/s3_tg_owner_loop.c" \
  "$ROOT/main/s3_tg_owner_service_espidf.c" \
  "$ROOT/main/s3_tg_commands.c" \
  "$ROOT/main/s3_tg_command_worker.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_owner_service.c" "$OUT/json.o" \
  -lm -o "$OUT/bridge"
"$OUT/bridge"

"$CC" $FLAGS $INC \
  "$ROOT/main/s3_tg_bot_menu.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_bot_menu.c" "$OUT/json.o" \
  -lm -o "$OUT/menu"
"$OUT/menu"

"$CC" $FLAGS $INC -I"$ROOT/tests/host/tg_http_stubs" \
  "$ROOT/main/s3_tg_bot_menu.c" \
  "$ROOT/main/s3_tg_bot_menu_https.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_bot_menu_https.c" "$OUT/json.o" \
  -lm -o "$OUT/menu_https"
"$OUT/menu_https"

GATES="-DCONFIG_SECURE_BOOT_V2_ENABLED=1 -DCONFIG_SECURE_FLASH_ENC_ENABLED=1 -DCONFIG_NVS_ENCRYPTION=1 -DCONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC=1"
"$CC" $FLAGS -I"$STUB" -I"$ROOT/main" $GATES \
  "$ROOT/main/s3_tg_secure_cursor.c" \
  "$ROOT/tests/host/test_tg_secure_cursor.c" -o "$OUT/cursor_active"
"$OUT/cursor_active"
"$CC" $FLAGS -I"$STUB" -I"$ROOT/main" -DTG_TEST_UNSAFE=1 \
  "$ROOT/main/s3_tg_secure_cursor.c" \
  "$ROOT/tests/host/test_tg_secure_cursor.c" -o "$OUT/cursor_inactive"
"$OUT/cursor_inactive"

"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC "$ROOT/main/s3_tg_owner_loop.c" -o "$OUT/owner.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC "$ROOT/main/s3_tg_bot_menu.c" -o "$OUT/menu.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC -I"$ROOT/tests/host/tg_http_stubs" \
  "$ROOT/main/s3_tg_bot_menu_https.c" -o "$OUT/menu_https.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  -I"$STUB" -I"$ROOT/main" $GATES \
  "$ROOT/main/s3_tg_secure_cursor.c" -o "$OUT/cursor.plist"
 "$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC -I"$STUB" "$ROOT/main/s3_tg_owner_service_espidf.c" \
  -o "$OUT/bridge.plist"
echo TGCM2_ASAN_UBSAN_CLANG_ANALYZER_PASS

if "$CC" -std=c11 -DCONFIG_LOG_MAXIMUM_LEVEL=4 \
   $INC -I"$ROOT/tests/host/tg_http_stubs" \
   -c "$ROOT/main/s3_tg_bot_menu_https.c" -o "$OUT/unsafe.o" \
   >"$OUT/unsafe.log" 2>&1; then
    echo "SECURITY FAILURE: SDK DEBUG may leak menu bot token" >&2
    exit 1
fi
if ! grep -q "prohibits ESP-IDF SDK DEBUG" "$OUT/unsafe.log"; then
    echo "Unsafe SDK logging compile failed for an unexpected reason" >&2
    exit 1
fi
echo TGCM2_SDK_DEBUG_LOG_GATE_PASS
