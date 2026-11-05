#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np07-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs \
    ../np01/transport_owner.c ../np02/executor_evidence.c \
    ../np03/http_worker.c ../np06/worker_contract.c \
    release_proof.c sdk_event_release.c tests/test_release_proof.c \
    -o "$tmpdir/np07_test"
"$tmpdir/np07_test"

"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c release_proof.c -o "$tmpdir/proof.o"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -I tests/stubs -c sdk_event_release.c -o "$tmpdir/sdkport.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/proof.plist" release_proof.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -I tests/stubs \
    -o "$tmpdir/sdkport.plist" sdk_event_release.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pthread -I tests/stubs \
    -o "$tmpdir/test.plist" tests/test_release_proof.c
if nm -u "$tmpdir/proof.o" | grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'P33 FAIL: core has forbidden SDK/socket/heap/RTOS dependencies' >&2
    exit 1
fi
if nm -u "$tmpdir/sdkport.o" | grep -E '_(esp_http_client|socket|connect|malloc|calloc|realloc|free|xTask|vTask)'; then
    echo 'P33 FAIL: SDK-port has forbidden runtime networking dependencies' >&2
    exit 1
fi
echo 'P33 PASS: ASan/UBSan, Clang static analyzer, symbol audit'
