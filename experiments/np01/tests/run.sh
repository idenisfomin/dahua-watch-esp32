#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/np01-host.XXXXXXXX")"
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

CC="${CC:-clang}"
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    transport_owner.c tests/test_transport_owner.c -o "$tmpdir/np01_test"
"$tmpdir/np01_test"

"$CC" -std=c11 -O0 -Wall -Wextra -Werror -pedantic \
    -c transport_owner.c -o "$tmpdir/owner.o"
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/owner.plist" transport_owner.c
"$CC" --analyze -std=c11 -Wall -Wextra -Werror \
    -o "$tmpdir/tests.plist" tests/test_transport_owner.c
if nm -u "$tmpdir/owner.o" | grep -E '_(esp_|socket|connect|malloc|calloc|realloc|free|pthread_)'; then
    echo 'N30 FAIL: forbidden SDK/network/heap dependency in host owner' >&2
    exit 1
fi
printf '%s\n' 'N30 PASS: static analysis and no SDK/network/heap dependencies'
