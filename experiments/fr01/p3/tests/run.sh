#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p3-test-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 "$ROOT/freshness.c" "$ROOT/tests/test_freshness.c" -o "$OUT/test"
"$OUT/test"
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 "$ROOT/freshness.c" "$ROOT/../p2/drain.c" \
 "$ROOT/tests/test_composition.c" -o "$OUT/composition"
"$OUT/composition"
clang --analyze -std=c11 "$ROOT/freshness.c" -o "$OUT/freshness.plist"
clang --analyze -std=c11 "$ROOT/tests/test_composition.c" \
 -o "$OUT/composition.plist"
printf '%s\n' "P3_CLANG_ANALYZER_PASS"
