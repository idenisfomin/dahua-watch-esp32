#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/t201g-host-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -I"$ROOT/main" "$ROOT/main/observer.c" "$ROOT/tests/test.c" -o "$OUT/test"
"$OUT/test"
clang --analyze -std=c11 "$ROOT/main/observer.c" -o "$OUT/analyze.plist"

cc -std=c11 -Wall -Wextra -Werror -pthread -fsanitize=address,undefined "$ROOT/tests/gate.c" -o "$OUT/gate"
"$OUT/gate"
clang --analyze -std=c11 "$ROOT/tests/gate.c" -o "$OUT/gate.plist"

if [ "${T201G_TSAN:-0}" = 1 ]; then
 cc -std=c11 -pthread -fsanitize=thread "$ROOT/tests/gate.c" -o "$OUT/tsan"
 "$OUT/tsan"
fi
sh "$ROOT/tests/controller_host/run.sh"
if [ "${T201G_TSAN:-0}" = 1 ]; then
 CONTROLLER_TSAN=1 sh "$ROOT/tests/controller_host/run.sh"
fi
