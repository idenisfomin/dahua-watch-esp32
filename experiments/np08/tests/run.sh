#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np08-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs \
    ../np01/transport_owner.c ../np06/worker_contract.c \
    loop_owner.c sdk_owned_loop.c tests/test_owned_loop.c \
    -o "$tmpdir/np08_test"
"$tmpdir/np08_test"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c loop_owner.c -o "$tmpdir/model.o"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -I tests/stubs -c sdk_owned_loop.c -o "$tmpdir/sdk.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/model.plist" loop_owner.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -I tests/stubs \
    -o "$tmpdir/sdk.plist" sdk_owned_loop.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pthread -I tests/stubs \
    -o "$tmpdir/test.plist" tests/test_owned_loop.c
if nm -u "$tmpdir/model.o" | grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'L36 FAIL: model references SDK, network, heap or task APIs' >&2
    exit 1
fi
if nm -u "$tmpdir/sdk.o" | grep -E '_(esp_http_client|socket|connect|malloc|calloc|realloc|free|xTask|vTask)'; then
    echo 'L36 FAIL: event adapter references HTTP/socket/task APIs' >&2
    exit 1
fi
echo 'L36 PASS: ASan/UBSan, analyzer, symbol audit'
