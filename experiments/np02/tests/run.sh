#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np02-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

CC="${CC:-clang}"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    ../np01/transport_owner.c executor_evidence.c \
    tests/test_executor_evidence.c -o "$tmpdir/np02_test"
"$tmpdir/np02_test"

"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c executor_evidence.c -o "$tmpdir/np02.o"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c ../np01/transport_owner.c -o "$tmpdir/np01.o"

"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/np02.plist" executor_evidence.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/np02_tests.plist" tests/test_executor_evidence.c

if nm -u "$tmpdir/np02.o" "$tmpdir/np01.o" | \
    grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'E32 FAIL: forbidden SDK/network/heap/FreeRTOS dependency' >&2
    exit 1
fi
echo 'E32 PASS: Clang static analysis and SDK/network/heap/FreeRTOS symbol audit'
