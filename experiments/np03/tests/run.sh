#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np03-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"

"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs \
    ../np01/transport_owner.c ../np02/executor_evidence.c \
    http_worker.c sdk_http_port.c tests/test_http_worker.c \
    -o "$tmpdir/np03_test"
"$tmpdir/np03_test"

"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c http_worker.c -o "$tmpdir/worker.o"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -I tests/stubs -c sdk_http_port.c -o "$tmpdir/sdkport.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/worker.plist" http_worker.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -I tests/stubs -o "$tmpdir/sdkport.plist" sdk_http_port.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -I tests/stubs -o "$tmpdir/test.plist" tests/test_http_worker.c

if nm -u "$tmpdir/worker.o" | grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'X32 FAIL: core depends on SDK/socket/heap/FreeRTOS' >&2
    exit 1
fi
if nm -u "$tmpdir/sdkport.o" | grep -E '_(esp_http_client_cancel_request|socket|connect|pthread_|xTask|vTask|xQueue)'; then
    echo 'X32 FAIL: port performs unapproved cancellation/network calls' >&2
    exit 1
fi
printf '%s\n' 'X32 PASS: ASan/UBSan, Clang static analyzer and symbol audit'
