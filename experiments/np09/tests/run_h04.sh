#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp="$(mktemp -d "${TMPDIR:-/tmp}/np09-h04.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
CC="${CC:-clang}"
python3 -m unittest discover -s tests -p 'test_h04_transcript.py' -q
python3 -m py_compile validate_h04.py tests/test_h04_transcript.py
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread \
    -DNP09_H04_HOST -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs ../np01/transport_owner.c ../np06/worker_contract.c \
    ../np08/loop_owner.c ../np08/sdk_owned_loop.c \
    h04_probe.c tests/h04_host_mock.c -o "$tmp/h04"
"$tmp/h04" >"$tmp/success"
python3 validate_h04.py "$tmp/success" | grep -Fxq 'TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)'
for i in $(seq 1 30); do
    "$tmp/h04" > "$tmp/repeat"
    python3 validate_h04.py "$tmp/repeat" >/dev/null
done
echo "H04 HOST PASS: 31 controlled pthread schedules, 32 posts + 4 rejections each"
for fault in create_task never_ready drop_wave_ack drop_late_ack wrong_core \
             create register post sdk_timeout dispatch drop_callback wrong_task unregister delete; do
    if H04_MOCK_FAILURE="$fault" "$tmp/h04" > "$tmp/fault" 2>&1; then
        echo "H04 FAILED: unexpectedly accepted $fault" >&2; exit 1
    fi
    if python3 validate_h04.py "$tmp/fault" >/dev/null 2>&1; then
        echo "H04 FAILED: bad log accepted $fault" >&2; exit 1
    fi
    case "$fault" in
        wrong_core|drop_wave_ack|drop_late_ack|post)
            if ! grep -Eq '^NP09H04[|]DIAG[|]stage=(wave_ack|late)[|]' "$tmp/fault"; then
                echo "H04 FAIL: diagnostic missing for $fault" >&2; exit 1
            fi
            ;;
    esac
    echo "H04 NEGATIVE_PASS: $fault"
done
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pedantic \
    -DNP09_H04_HOST -I tests/stubs -o "$tmp/h04.plist" h04_probe.c
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -DNP09_H04_HOST -I tests/stubs -c h04_probe.c -o "$tmp/h04.o"
if nm -u "$tmp/h04.o" | grep -E '_(esp_wifi|esp_http_client|socket|connect|vTaskDelete|esp_restart|esp_ota|nvs_)'; then
    echo "H04 prohibited networking/storage API used" >&2; exit 1
fi
if grep -Eq 'esp_wifi|esp_http_client|erase_flash|erase-flash|espefuse' \
       h04_probe.c h04_probe.h; then
    echo "H04 forbidden API reference" >&2; exit 1
fi
echo "NP09 H04 HOST PASS: 20 schema tests + 31 pthread runs + 14 fault modes + analyzers"
