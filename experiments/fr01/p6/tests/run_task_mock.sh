#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d /tmp/fr01p6-task-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -pthread \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/tests/stubs" -I"$ROOT/../p5/tests/stubs" \
 "$ROOT/task_adapter.c" "$ROOT/lifecycle.c" \
 "$ROOT/../p5/rtos_bridge.c" "$ROOT/../p5/owner.c" \
 "$ROOT/../p4/coordinator.c" "$ROOT/../p3/freshness.c" \
 "$ROOT/../p2/drain.c" "$ROOT/../p5/tests/stubs/queue_mock.c" \
 "$ROOT/tests/stubs/task_mock.c" "$ROOT/tests/test_task_start.c" \
 -o "$OUT/test"
"$OUT/test"
