#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np09-h03.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"

python3 -m unittest discover -s tests -p 'test_h03_transcript.py' -q
python3 -m py_compile validate_h03.py tests/test_h03_transcript.py

"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
    -pthread -DNP09_H03_HOST -fsanitize=address,undefined \
    -fno-omit-frame-pointer -I tests/stubs \
    ../np01/transport_owner.c ../np06/worker_contract.c \
    ../np08/loop_owner.c ../np08/sdk_owned_loop.c \
    hil_probe.c h03_probe.c tests/h03_host_mock.c -o "$tmpdir/h03"

"$tmpdir/h03" > "$tmpdir/success.log"
python3 validate_h03.py "$tmpdir/success.log" > "$tmpdir/passcheck"
grep -Fxq 'TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)' "$tmpdir/passcheck"
echo 'H03 R34-R38/R45-R46: C host pthread late producer, 2 blocked posts, exactly one SDK post PASS'

for scenario in create_task ready_timeout late_stop_timeout late_retire_timeout start_timeout; do
    if H03_MOCK_FAILURE="$scenario" "$tmpdir/h03" > "$tmpdir/fail.log" 2>&1; then
        echo "H03 FAIL: accepted task fault: $scenario" >&2
        exit 1
    fi
    if python3 validate_h03.py "$tmpdir/fail.log" >/dev/null 2>&1; then
        echo "H03 FAIL: accepted bad task transcript: $scenario" >&2
        exit 1
    fi
    echo "H03 NEGATIVE_TASK_PASS: $scenario"
done
for scenario in create register post dispatch drop_callback wrong_task unregister delete; do
    if NP09_MOCK_FAILURE="$scenario" "$tmpdir/h03" > "$tmpdir/fail.log" 2>&1; then
        echo "H03 FAIL: accepted SDK fault: $scenario" >&2
        exit 1
    fi
    if python3 validate_h03.py "$tmpdir/fail.log" >/dev/null 2>&1; then
        echo "H03 FAIL: accepted bad SDK transcript: $scenario" >&2
        exit 1
    fi
    echo "H03 NEGATIVE_SDK_PASS: $scenario"
done

# Independent log mutation checks from frozen H03 oracle, no oracle changes.
python3 - "$tmpdir/success.log" <<'PY'
from pathlib import Path
import sys
from validate_h03 import validate_text,H03TranscriptError
text=Path(sys.argv[1]).read_text()
cases=[
 text.replace("name=late_stop|status=blocked","name=late_stop|status=ok"),
 text.replace("name=late_retire|status=blocked","name=late_retire|status=ok"),
 text.replace("name=dispatch|status=ok|hits=1","name=dispatch|status=ok|hits=2"),
 text.replace("NP09H03|END|result=pass","NP09H03|END|result=fail"),
 text+"NP09H03|EVENT|name=late_stop|status=blocked|hits=1\n",
]
for i,mutated in enumerate(cases):
    assert mutated!=text
    try:
        validate_text(mutated)
    except H03TranscriptError:
        print(f"H03_NEGATIVE_LOG_MUTATION_PASS: {i+1}")
    else:
        raise SystemExit(f"H03 parser accepted mutation {i+1}")
PY

"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pedantic \
    -DNP09_H03_HOST -I tests/stubs -o "$tmpdir/h03.plist" h03_probe.c
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -DNP09_H03_HOST -I tests/stubs -c h03_probe.c -o "$tmpdir/h03.o"
if nm -u "$tmpdir/h03.o" | grep -E '_(esp_wifi|esp_http_client|socket|connect|vTaskDelete|esp_restart|esp_ota|nvs_)'; then
    echo 'H03 FAIL: unexpected network/OTA/NVS/task-delete symbol' >&2
    exit 1
fi
test "$(grep -c 'default n' idf/main/Kconfig.projbuild)" -ge 2
if grep -Eq 'esp_wifi|esp_http_client|erase_flash|erase-flash|espefuse' \
    h03_probe.c h03_probe.h; then
    echo 'H03 FAIL: unwanted hardware API reference' >&2
    exit 1
fi
echo 'NP09 H03 HOST PASS: 19 parser tests, 13 fake task/SDK faults, 5 log mutations, sanitizer + analyzer'
