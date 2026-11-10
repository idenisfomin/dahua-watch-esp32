#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np06-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs \
    ../np01/transport_owner.c worker_contract.c sdk_worker.c \
    tests/test_worker_contract.c -o "$tmpdir/np06_test"
"$tmpdir/np06_test"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c worker_contract.c -o "$tmpdir/contract.o"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -I tests/stubs -c sdk_worker.c -o "$tmpdir/sdk.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/contract.plist" worker_contract.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -I tests/stubs \
    -o "$tmpdir/sdk.plist" sdk_worker.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pthread -I tests/stubs \
    -o "$tmpdir/test.plist" tests/test_worker_contract.c
if nm -u "$tmpdir/contract.o" | \
    grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'W35 FAIL: core references forbidden SDK/network/heap symbols' >&2
    exit 1
fi
if nm -u "$tmpdir/sdk.o" | \
    grep -E '_(vTaskDelete|esp_http_client|socket|connect|malloc|calloc|realloc|free)'; then
    echo 'W35 FAIL: SDK worker calls destructive task delete/network APIs' >&2
    exit 1
fi
echo 'W35 PASS: ASan/UBSan, Clang analyzer and no destructive symbols'
