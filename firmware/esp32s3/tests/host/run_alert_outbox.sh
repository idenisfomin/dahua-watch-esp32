#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
OUT=$(mktemp -d /tmp/s3-outbox-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
"$CC" -std=c11 -O1 -g -fsanitize=address,undefined \
  -Wno-deprecated-declarations -I"$SDK/components/json/cJSON" \
  -c "$SDK/components/json/cJSON/cJSON.c" -o "$OUT/cjson.o"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" -I"$SDK/components/json/cJSON" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/main/s3_alert_outbox.c" \
  "$ROOT/main/s3_telegram_delivery.c" \
  "$ROOT/tests/host/test_alert_outbox.c" "$OUT/cjson.o" \
  -lm -o "$OUT/test"
"$OUT/test"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"$ROOT/main" \
  "$ROOT/main/s3_account_monitor.c" \
  "$ROOT/main/s3_alert_outbox.c" \
  "$ROOT/tests/host/test_alert_outbox_matrix.c" \
  -o "$OUT/matrix"
"$OUT/matrix"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
  -I"$ROOT/main" "$ROOT/main/s3_alert_outbox.c" \
  -o "$OUT/alert_outbox.plist"
echo "S3_M2B1_CLANG_ANALYZER_PASS"
