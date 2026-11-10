#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
OUT=$(mktemp -d /tmp/t201g1-controller-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
if [ "${CONTROLLER_TSAN:-0}" = 1 ]; then FLAGS="-fsanitize=thread"; fi
cc -std=c11 -D_DARWIN_C_SOURCE -g -O1 -Wall -Wextra -Werror -pedantic -pthread $FLAGS -I"$ROOT/stubs" "$ROOT/test_controller.c" "$ROOT/sdk_stubs.c" "$ROOT/../../main/observer.c" -o "$OUT/test"
for n in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 20 21 22 23 24 25 30 31 32 33 34 35 36 37 38 39 40 41 50 51 52 53 54 55 56 57 58 59 60 61 62 63 64; do
 "$OUT/test" "$n" >"$OUT/scenario" 2>&1
 cat "$OUT/scenario" >>"$OUT/output"
 if [ "$n" = 50 ]; then
  # Original event stays visible even when its state transition is rejected.
  rg -q 'seq=1 .*event=1 phase_allowed=0 .*link=0 ip_observed=0 ip_snapshot_valid=0 .*gate=CLOSED source=UNKNOWN producer=UNKNOWN' "$OUT/scenario"
 fi
 echo "CONTROLLER_SCENARIO_$n PASS"
done
if rg 'fixture-test|fixture-password' "$OUT/output"; then echo SECRET_LEAK; exit 1; fi
clang --analyze -std=c11 -D_DARWIN_C_SOURCE -I"$ROOT/stubs" "$ROOT/../../main/controller.c" -o "$OUT/analyze.plist"
echo REAL_CONTROLLER_ALL_PASS
