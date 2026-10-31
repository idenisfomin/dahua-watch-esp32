#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../barrier" && pwd)
OUT=$(mktemp -d /tmp/t201f-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer "$ROOT/model.c" "$ROOT/test.c" -o "$OUT/test"
"$OUT/test"
clang --analyze -std=c11 "$ROOT/model.c" -o "$OUT/analysis.plist"
