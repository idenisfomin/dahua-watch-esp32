#!/bin/sh
# S3-TGCM3: offline owner bootstrap model + encrypted NVS adapter mocks.
# NO live Telegram/Dahua, secret, serial, Flash, NVS or eFuse actions.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
CC=${CC:-clang}
OUT=$(mktemp -d /tmp/s3-tgcm3-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM

FLAGS="-std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer"
INC="-I$ROOT/main -I$SDK/components/json/cJSON"
STUB="-I$ROOT/tests/host/tg_secure_stubs"
GATES="-DCONFIG_SECURE_BOOT_V2_ENABLED=1 -DCONFIG_SECURE_FLASH_ENC_ENABLED=1 -DCONFIG_NVS_ENCRYPTION=1 -DCONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC=1"

"$CC" $FLAGS $INC -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/cjson.o"

"$CC" $FLAGS $INC \
  "$ROOT/main/s3_tg_bootstrap_model.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/tests/host/test_tg_bootstrap_model.c" "$OUT/cjson.o" \
  -lm -o "$OUT/model"
"$OUT/model"

COMMON="$ROOT/main/s3_tg_secure_owner_store.c $ROOT/main/s3_tg_secure_cursor.c $ROOT/main/s3_telegram_delivery.c $ROOT/main/s3_account_monitor.c $ROOT/tests/host/test_tg_provision_storage.c"
"$CC" $FLAGS $INC $STUB $GATES $COMMON "$OUT/cjson.o" -lm -o "$OUT/secure"
"$OUT/secure"

"$CC" $FLAGS $INC $STUB -DTG_TEST_UNSAFE=1 \
  $COMMON "$OUT/cjson.o" -lm -o "$OUT/insecure"
"$OUT/insecure"

"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC "$ROOT/main/s3_tg_bootstrap_model.c" -o "$OUT/model.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC $STUB $GATES "$ROOT/main/s3_tg_secure_owner_store.c" -o "$OUT/store.plist"
"$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror \
  $INC $STUB $GATES "$ROOT/main/s3_tg_secure_cursor.c" -o "$OUT/cursor.plist"
echo TGCM3_ASAN_UBSAN_CLANG_ANALYZER_PASS
