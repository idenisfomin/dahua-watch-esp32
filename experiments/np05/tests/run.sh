#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np05-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
CC="${CC:-clang}"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I tests/stubs \
    ../np01/transport_owner.c ../np02/executor_evidence.c \
    ../np03/http_worker.c ../np04/owner_queue.c \
    mpsc_owner.c sdk_queue.c tests/test_mpsc_owner.c \
    -o "$tmpdir/np05_test"
"$tmpdir/np05_test"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic -c mpsc_owner.c -o "$tmpdir/mpsc_owner.o"
"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic -I tests/stubs -c sdk_queue.c -o "$tmpdir/sdk_queue.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -o "$tmpdir/mpsc_owner.plist" mpsc_owner.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -I tests/stubs -o "$tmpdir/sdk_queue.plist" sdk_queue.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pthread -I tests/stubs -o "$tmpdir/tests.plist" tests/test_mpsc_owner.c
if nm -u "$tmpdir/mpsc_owner.o" | grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_|xTask|vTask|xQueue)'; then
    echo 'M34 FAIL: mailbox core has SDK/network/heap/RTOS dependencies' >&2
    exit 1
fi
if nm -u "$tmpdir/sdk_queue.o" | grep -E '_(socket|connect|malloc|calloc|realloc|free|xTask|vTask|xQueueSendFromISR)'; then
    echo 'M34 FAIL: SDK wrapper performs unsupported calls' >&2
    exit 1
fi
printf '%s\n' 'M34 PASS: ASan/UBSan, Clang static analyzer and symbol audit'
