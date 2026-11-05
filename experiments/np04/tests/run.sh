#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np04-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"

"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    ../np01/transport_owner.c ../np02/executor_evidence.c \
    ../np03/http_worker.c owner_queue.c tests/test_owner_queue.c \
    -o "$tmpdir/np04_test"
"$tmpdir/np04_test"

"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c owner_queue.c -o "$tmpdir/owner_queue.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/owner_queue.plist" owner_queue.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pthread \
    -o "$tmpdir/test_owner_queue.plist" tests/test_owner_queue.c
if nm -u "$tmpdir/owner_queue.o" | grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'Q31 FAIL: owner queue depends on SDK/network/heap/FreeRTOS' >&2
    exit 1
fi
echo 'Q31 PASS: ASan/UBSan, analyzer, no SDK/network/heap/FreeRTOS symbols'
