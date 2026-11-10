#!/bin/sh
# T-202 real-Dahua read-only oracle (RPC2 engine + snapshot), host only.
# No network, no credentials, no ESP32. ASan/UBSan, analyzer, mutation controls.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
CJSON="$SDK/components/json/cJSON"
OUT=$(mktemp -d "${TMPDIR:-/tmp}/t202-oracle-XXXXXX")
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
CFLAGS="-std=c11 -D_DARWIN_C_SOURCE -DDAHUA_NATIVE_TEST -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"

# build <srcdir> <test.c> <exe>
build() {
    # shellcheck disable=SC2086
    "$CC" $CFLAGS $SAN -I"$1" -I"$CJSON" \
        "$1/dahua_rpc2_client.c" "$1/dahua_default_auth.c" "$1/dahua_snapshot.c" \
        "$ROOT/tests/host/$2" "$CJSON/cJSON.c" -lm -o "$3"
}

build "$ROOT/main" test_t202_oracle.c "$OUT/oracle"
"$OUT/oracle" > "$OUT/oracle.log"
grep -Fqx T202_ORACLE_RPC2_ALL_PASS "$OUT/oracle.log"
echo "T202 ORACLE R01-R22: $(grep -c '_PASS$' "$OUT/oracle.log") checks PASS (ASan/UBSan)"

build "$ROOT/main" test_t202_snapshot_wipe.c "$OUT/wipe"
"$OUT/wipe" > "$OUT/wipe.log"
grep -Fqx T202_SNAPSHOT_WIPE_ALL_PASS "$OUT/wipe.log"
echo 'T202 R16 FREED-HEAP WIPE: PASS'

# shellcheck disable=SC2086
"$CC" --analyze $CFLAGS -I"$ROOT/main" -I"$CJSON" \
    "$ROOT/main/dahua_rpc2_client.c" -o "$OUT/a1.plist"
# shellcheck disable=SC2086
"$CC" --analyze $CFLAGS -I"$ROOT/main" -I"$CJSON" \
    "$ROOT/main/dahua_snapshot.c" -o "$OUT/a2.plist"
echo 'T202 CLANG STATIC ANALYZER: PASS'

# Mutation controls: each deliberate defect must be rejected by a test.
# mutate <id> <file> <needle> <replacement> <test.c>
mutate() {
    dir="$OUT/mut_$1"
    mkdir -p "$dir"
    cp "$ROOT"/main/dahua_*.c "$ROOT"/main/dahua_*.h "$dir/"
    python3 - "$dir/$2" "$3" "$4" <<'PY'
import sys
from pathlib import Path
p, needle, repl = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
src = p.read_text()
assert src.count(needle) == 1, f"needle not unique in {p.name}: {needle!r}"
p.write_text(src.replace(needle, repl))
PY
    build "$dir" "$5" "$dir/exe"
    if ( "$dir/exe" > "$dir/log" 2>&1 ) 2>/dev/null; then
        echo "T202 MUTANT $1 SURVIVED" >&2
        exit 1
    fi
    if ! grep -q 'Assertion failed' "$dir/log"; then
        echo "T202 MUTANT $1 died without an oracle assertion" >&2
        exit 1
    fi
    echo "T202 MUTANT $1 KILLED"
}
mutate K01_empty_list_accepted dahua_snapshot.c \
    'if (count<1) goto cleanup;' '' test_t202_oracle.c
mutate K02_tree_not_wiped dahua_snapshot.c \
    '    wipe_tree(root);
    cJSON_Delete(root);' '    (void)wipe_tree;
    cJSON_Delete(root);' test_t202_snapshot_wipe.c
mutate K03_logout_hidden dahua_rpc2_client.c \
    't->logout = logged_out ? DAHUA_RPC2_LOGOUT_CONFIRMED' \
    't->logout = 1 ? DAHUA_RPC2_LOGOUT_CONFIRMED' test_t202_oracle.c
mutate K07_no_logout_after_list_failure dahua_rpc2_client.c \
    '    if (session_seen) {' \
    '    if (session_seen && status == DAHUA_RPC2_UNVERIFIED) {' test_t202_oracle.c
mutate K08_no_depth_bound dahua_snapshot.c \
    '    if (!json) return false;
    unsigned depth=0;' '    if (!json) return false;
    return true;
    unsigned depth=0;' test_t202_oracle.c
echo 'T202_ORACLE_HOST_PASS: R01-R22, R16 wipe, ASan/UBSan, analyzer, 5/5 mutants killed'
