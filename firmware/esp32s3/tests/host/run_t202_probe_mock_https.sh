#!/bin/sh
# T-202 oracle M01-M19: Mac CLI with real libcurl TLS against a LOOPBACK mock
# Dahua. No Dahua, no LAN, no real credentials. Mutation controls K04-K06.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../../.." && pwd)
SDK=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.6}
CJSON="$SDK/components/json/cJSON"
OUT=$(mktemp -d "${TMPDIR:-/tmp}/t202-mock-https-XXXXXX")
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
CC=${CC:-clang}
PY=${PYTHON:-/usr/bin/python3}
FLAGS="-std=c11 -D_DARWIN_C_SOURCE -DDAHUA_NATIVE_TEST -O1 -g -Wall -Wextra -Werror -Wno-deprecated-declarations -pedantic"
MAIN="$ROOT/firmware/esp32s3/main"

# probe <source.c> <exe> [extra flags]
probe() {
    src=$1; exe=$2; shift 2
    # shellcheck disable=SC2086
    "$CC" $FLAGS "$@" -I"$MAIN" -I"$CJSON" "$src" \
        "$MAIN/dahua_rpc2_client.c" "$MAIN/dahua_default_auth.c" \
        "$MAIN/dahua_snapshot.c" "$CJSON/cJSON.c" -lcurl -lm -o "$exe"
}

probe "$ROOT/tools/t202_readonly_probe.c" "$OUT/prod"
probe "$ROOT/tools/t202_readonly_probe.c" "$OUT/test" -DT202_TEST_LOOPBACK \
    -fsanitize=address,undefined -fno-omit-frame-pointer
if strings "$OUT/prod" | grep -Fq '127.0.0.1'; then
    echo 'T202 FAIL: production probe contains the loopback test allowance' >&2
    exit 1
fi
"$PY" "$ROOT/tools/test_t202_probe_mock_https.py" "$OUT/test" "$OUT/prod"

# mutate <id> <scenario-ids> <needle> <replacement> [<needle> <replacement>]
mutate() {
    id=$1; only=$2; shift 2
    "$PY" - "$ROOT/tools/t202_readonly_probe.c" "$OUT/mut_$id.c" "$@" <<'PY'
import sys
from pathlib import Path
src = Path(sys.argv[1]).read_text()
pairs = sys.argv[3:]
for needle, repl in zip(pairs[0::2], pairs[1::2]):
    assert src.count(needle) == 1, needle
    src = src.replace(needle, repl)
Path(sys.argv[2]).write_text(src)
PY
    probe "$OUT/mut_$id.c" "$OUT/mut_$id" -DT202_TEST_LOOPBACK
    if "$PY" "$ROOT/tools/test_t202_probe_mock_https.py" "$OUT/mut_$id" "$OUT/prod" \
            --only "$only" > "$OUT/mut_$id.log" 2>&1; then
        echo "T202 MUTANT $id SURVIVED" >&2
        exit 1
    fi
    echo "T202 MUTANT $id KILLED ($only)"
}
mutate K04_no_verify_peer M03 \
    'OPT(CURLOPT_SSL_VERIFYPEER,1L);
    OPT(CURLOPT_SSL_VERIFYHOST,2L);
    OPT(CURLOPT_CAINFO,t->ca);
    OPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPT(CURLOPT_HTTP_VERSION' \
    'OPT(CURLOPT_SSL_VERIFYPEER,0L);
    OPT(CURLOPT_SSL_VERIFYHOST,2L);
    OPT(CURLOPT_CAINFO,t->ca);
    OPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPT(CURLOPT_HTTP_VERSION'
mutate K05_no_verify_host M04 \
    'OPT(CURLOPT_SSL_VERIFYHOST,2L);
    OPT(CURLOPT_CAINFO,t->ca);
    OPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPT(CURLOPT_HTTP_VERSION' \
    'OPT(CURLOPT_SSL_VERIFYHOST,0L);
    OPT(CURLOPT_CAINFO,t->ca);
    OPT(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPT(CURLOPT_HTTP_VERSION'
mutate K06_follow_redirect M15 \
    'OPT(CURLOPT_FOLLOWLOCATION,0L);' 'OPT(CURLOPT_FOLLOWLOCATION,1L);' \
    'OPT(CURLOPT_MAXREDIRS,0L);' 'OPT(CURLOPT_MAXREDIRS,1L);'
echo 'T202_PROBE_MOCK_HTTPS_HOST_PASS: M01-M19 real TLS on loopback, 3/3 mutants killed'
