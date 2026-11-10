#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np09-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"

python3 -m unittest discover -s tests -p 'test_transcript.py' -q
python3 tests/mutation_controls.py
python3 -m py_compile validate_transcript.py tests/test_transcript.py \
    tests/mutation_controls.py

# Compile the EXACT NP09 test generator against host SDK doubles:
# this runs ONLY on Mac, never on the device.
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs \
    ../np01/transport_owner.c ../np06/worker_contract.c \
    ../np08/loop_owner.c ../np08/sdk_owned_loop.c \
    hil_probe.c tests/host_probe_mock.c -o "$tmpdir/probe"

"$tmpdir/probe" >"$tmpdir/success.log"
python3 validate_transcript.py "$tmpdir/success.log" >"$tmpdir/validation.txt"
grep -Fxq 'TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)' "$tmpdir/validation.txt"
echo 'R30 PASS: C candidate synthetic log matches strict parser (NOT HIL)'

for scenario in create register post dispatch drop_callback wrong_task unregister delete; do
    if NP09_MOCK_FAILURE="$scenario" "$tmpdir/probe" >"$tmpdir/$scenario.log" 2>&1; then
        echo "R31 FAIL: synthetic SDK failure returned success: $scenario" >&2
        exit 1
    fi
    if python3 validate_transcript.py "$tmpdir/$scenario.log" \
            >"$tmpdir/$scenario.out" 2>&1; then
        echo "R31 FAIL: parser accepted synthetic SDK failure: $scenario" >&2
        exit 1
    fi
    echo "R31 PASS: injected SDK $scenario rejected"
done

# The C test function does not claim a runtime leak threshold; parser must
# independently reject bad memory metrics even if stages were successful.
NP09_MOCK_FAILURE=zero_metric "$tmpdir/probe" >"$tmpdir/zero_metric.log"
if python3 validate_transcript.py "$tmpdir/zero_metric.log" \
        >"$tmpdir/zero_metric.out" 2>&1; then
    echo 'R32 FAIL: invalid heap metric accepted' >&2
    exit 1
fi
echo 'R32 PASS: independently reject invalid heap metric'

"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pedantic \
    -I tests/stubs -o "$tmpdir/hil.plist" hil_probe.c
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic -I tests/stubs \
    -c hil_probe.c -o "$tmpdir/hil.o"
if nm -u "$tmpdir/hil.o" | grep -E \
    '_(esp_wifi|esp_http_client|socket|connect|vTaskDelete|esp_restart|esp_ota)'; then
    echo 'R33 FAIL: unexpected runtime network/OTA/task-delete dependency' >&2
    exit 1
fi

if ! grep -Fq 'default n' idf/main/Kconfig.projbuild; then
    echo 'NP09 FAIL: HIL autorun lacks safe default n' >&2
    exit 1
fi
if grep -Eq 'esp_wifi|esp_http_client|erase_flash|erase-flash|espefuse' \
    hil_probe.c hil_probe.h idf/main/main.c; then
    echo 'NP09 FAIL: forbidden hardware/network SDK references' >&2
    exit 1
fi
echo 'NP09 HOST PASS: 24 schema cases + 4 mutations + 10 C fault/memory modes + analyzer'
