#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p2-review-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  "$ROOT/drain.c" "$ROOT/ledger.c" "$ROOT/tests/independent_checks.c" \
  -o "$OUT/independent_checks"
"$OUT/independent_checks"
clang --analyze -std=c11 "$ROOT/tests/independent_checks.c" -o "$OUT/checks.plist"
