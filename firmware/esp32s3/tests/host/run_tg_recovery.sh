#!/bin/sh
# Pure host tests. No serial, network, device operations or real credentials.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
CC=${CC:-clang}
OUT=$(mktemp -d /tmp/s3-tgcm4-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
FLAGS="-std=c11 -D_DARWIN_C_SOURCE -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer"
INC="-I$ROOT/main -I$SDK/components/json/cJSON"
STUB="-I$ROOT/tests/host/tg_secure_stubs"
GATES="-DCONFIG_SECURE_BOOT_V2_ENABLED=1 -DCONFIG_SECURE_FLASH_ENC_ENABLED=1 -DCONFIG_NVS_ENCRYPTION=1 -DCONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC=1 -DCONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID=0"
"$CC" $FLAGS $INC "$ROOT/main/s3_tg_owner_auth.c" "$ROOT/tests/host/test_tg_owner_auth.c" -o "$OUT/auth"
"$OUT/auth"
"$CC" $FLAGS $INC -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/json.o"
COMMON="$ROOT/main/s3_tg_commands.c $ROOT/main/s3_tg_command_worker.c $ROOT/main/s3_tg_recovery.c $ROOT/main/s3_tg_secure_owner_store.c $ROOT/main/s3_tg_secure_cursor.c $ROOT/main/s3_telegram_delivery.c $ROOT/main/s3_account_monitor.c $ROOT/tests/host/test_tg_recovery.c"
"$CC" $FLAGS $INC $STUB $GATES $COMMON "$OUT/json.o" -lm -o "$OUT/recovery"
"$OUT/recovery"
"$CC" $FLAGS $INC $STUB -DTG_TEST_UNSAFE=1 $COMMON "$OUT/json.o" -lm -o "$OUT/insecure"
"$OUT/insecure"
"$CC" $FLAGS $INC $STUB $GATES "$ROOT/main/s3_n1b1_secure_storage.c" "$ROOT/main/s3_tg_secure_cursor.c" "$ROOT/main/s3_tg_owner_auth_espidf.c" "$ROOT/tests/host/test_tg_protected_init.c" -o "$OUT/init"
"$OUT/init"
for src in s3_tg_owner_auth s3_tg_recovery s3_tg_owner_auth_espidf s3_n1b1_secure_storage; do
    "$CC" --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror $INC $STUB $GATES "$ROOT/main/$src.c" -o "$OUT/$src.plist"
done
echo TGCM4_ASAN_UBSAN_CLANG_ANALYZER_PASS
