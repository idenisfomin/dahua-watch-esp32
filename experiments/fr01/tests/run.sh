#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
REPO=$(CDPATH= cd -- "$ROOT/../.." && pwd)
SDK_STUBS="$REPO/firmware/esp32s3-diagnostic/tests/controller_host"
OUT=$(mktemp -d /tmp/fr01-tests-XXXXXX)
trap 'rm -rf "$OUT"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer \
 "$ROOT/recovery_policy.c" "$ROOT/tests/test_policy.c" -o "$OUT/policy"
"$OUT/policy"
clang --analyze -std=c11 "$ROOT/recovery_policy.c" -o "$OUT/policy.plist"
cc -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror -pedantic -g -O1 -pthread \
 -fsanitize=address,undefined -fno-omit-frame-pointer -I"$SDK_STUBS/stubs" \
 "$ROOT/tests/controller_counterexample.c" "$SDK_STUBS/sdk_stubs.c" \
 "$REPO/firmware/esp32s3-diagnostic/main/observer.c" -o "$OUT/counterexample"
"$OUT/counterexample" > "$OUT/result" 2>&1
# POSIX grep is part of the host baseline; a tool/read error must fail closed.
if grep -qE 'fixture-test|fixture-password' "$OUT/result"; then
 exit 1
else
 status=$?
 [ "$status" -eq 1 ] || exit "$status"
fi
grep -E 'COUNTEREXAMPLE|FR01_' "$OUT/result"
