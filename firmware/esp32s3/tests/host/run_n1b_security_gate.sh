#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d /tmp/s3-n1b-gate-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
FLAGS="-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
"$CC" $FLAGS $SAN -I"$ROOT/main" \
 "$ROOT/main/s3_n1b_security_gate.c" \
 "$ROOT/tests/host/test_n1b_security_gate.c" -o "$OUT/gate"
"$OUT/gate"
for variant in unset configured; do
  DEFS=""
  if [ "$variant" = configured ]; then
    DEFS="-DCONFIG_SECURE_BOOT_V2_ENABLED=1 -DCONFIG_SECURE_FLASH_ENC_ENABLED=1 -DCONFIG_NVS_ENCRYPTION=1"
  fi
  "$CC" $FLAGS $SAN $DEFS -I"$ROOT/tests/host/n1b_fakes" -I"$ROOT/main" \
    "$ROOT/main/s3_n1b_security_gate.c" \
    "$ROOT/main/s3_n1b_security_gate_espidf.c" \
    "$ROOT/tests/host/test_n1b_sdk_probe.c" -o "$OUT/probe-$variant"
  "$OUT/probe-$variant"
done
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -I"$ROOT/main" "$ROOT/main/s3_n1b_security_gate.c" \
    -o "$OUT/gate.plist"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -DCONFIG_SECURE_BOOT_V2_ENABLED=1 -DCONFIG_SECURE_FLASH_ENC_ENABLED=1 \
    -I"$ROOT/tests/host/n1b_fakes" -I"$ROOT/main" \
    "$ROOT/main/s3_n1b_security_gate_espidf.c" \
    -o "$OUT/sdk.plist"
echo "S3_N1B0_ANALYZER_PASS"
