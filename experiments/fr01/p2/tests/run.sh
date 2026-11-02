#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p2-host-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
for name in ledger drain; do
 cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 -pthread -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT/$name.c" "$ROOT/tests/test_$name.c" -o "$OUT/$name"
 "$OUT/$name"
 clang --analyze -std=c11 "$ROOT/$name.c" -o "$OUT/$name.plist"
done
if [ "${P2_TSAN:-0}" = 1 ]; then
 cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 -pthread -fsanitize=thread "$ROOT/drain.c" "$ROOT/tests/test_drain.c" -o "$OUT/tsan"
 "$OUT/tsan"
fi
