#!/bin/sh
# Frozen NP09/H05 host oracle runner; no ESP32, no network, no flashing.
set -eu
cd "$(dirname "$0")/../../.."
tmp="$(mktemp -d "${TMPDIR:-/tmp}/np09-h05.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
CC="${CC:-clang}"
COMMON="-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -pthread -fsanitize=address,undefined -fno-omit-frame-pointer"
STUB="-I experiments/np08/tests/stubs"
MODELS="experiments/np01/transport_owner.c experiments/np06/worker_contract.c"
SDK="experiments/np08/sdk_owned_loop.c"
TEST="experiments/np09/tests/h05_held_sdk_host.c"
# shellcheck disable=SC2086
"$CC" $COMMON $STUB $MODELS experiments/np08/loop_owner.c "$SDK" "$TEST" -o "$tmp/h05"
"$tmp/h05" > "$tmp/h05.log"
grep -Fqx 'NP09_H05_HOST_ORACLE_PASS (NOT_HIL_VERIFIED)' "$tmp/h05.log"
for marker in 'HELD_SUCCESS_STOP_WAIT_RELEASE_RETIRE_PASS' \
              'HELD_SDK_FAILURE_QUARANTINED_PASS' \
              'LEASE_TIMEOUT_FAIL_CLOSED_NO_CLEANUP_PASS' \
              'NO_ENTERED_WITNESS_REJECTED_PASS'; do
    grep -Fq "$marker" "$tmp/h05.log"
done
echo 'H05 SUCCESS/ERROR/TIMEOUT/NO-ENTERED: PASS'
for n in 1 2 3 4 5 6 7 8 9 10; do
    "$tmp/h05" --h05-only > "$tmp/repeat.log"
    grep -Fqx 'NP09_H05_HOST_ORACLE_PASS (NOT_HIL_VERIFIED)' "$tmp/repeat.log"
done
echo 'H05 REPEAT: 10 controlled pthread schedules PASS'

# Deliberately break the actual lease-count release barrier in a temporary
# isolated source copy; the H05-only test must reject it via its own assertion.
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
src=Path("experiments/np08/loop_owner.c").read_text()
needle="if(o->dispatching || np08_lease_count(o)!=0U ||"
assert src.count(needle)==1
mutated=src.replace(needle, "if(o->dispatching || false ||")
assert mutated!=src
Path(sys.argv[1],"loop_owner_mutant.c").write_text(mutated)
PY
# shellcheck disable=SC2086
"$CC" $COMMON $STUB -I experiments/np08 $MODELS "$tmp/loop_owner_mutant.c" \
    "$SDK" "$TEST" -o "$tmp/h05_mutant"
if "$tmp/h05_mutant" --h05-only > "$tmp/mutant.log" 2>&1; then
    echo 'H05 FAIL: test accepted premature SDK cleanup mutation' >&2
    exit 1
fi
if ! grep -Eq 'FAIL .*h05_held_sdk_host[.]c:' "$tmp/mutant.log"; then
    echo 'H05 FAIL: mutant rejected without H05-specific assertion' >&2
    exit 1
fi
echo 'H05 NEGATIVE MUTATION: premature unregister with held lease REJECTED'

# Race interleaving gate: inject a test-only hook between owner phase reads
# and the final zero-lease observation, without modifying production sources.
# Build both the current fix and a temporary pre-fix source mutant.
python3 - "$tmp" <<'PYTEST'
from pathlib import Path
import sys
folder=Path(sys.argv[1])
src=Path("experiments/np08/loop_owner.c").read_text()
hook="    if(o->dispatching || np08_lease_count(o)!=0U ||"
assert src.count(hook)==1
instrumented=('''#ifdef NP08_H05_PHASE_RACE_TEST
    extern void np08_test_before_lease_sample(void);
    np08_test_before_lease_sample();
#endif
'''+hook)
fix='''    /* The initial phase reads above may predate a concurrent SDK error.
     * That producer must publish FAILED before dropping its final lease;
     * once our seq_cst lease sample observed zero, re-read phase with
     * acquire ordering BEFORE any SDK unregister can be authorized. */
    const np08_phase final_phase=np08_get_phase(o);
    if(final_phase!=NP08_STOPPED)
        return final_phase==NP08_FAILED ? NP08_QUARANTINED : NP08_BLOCKED;
'''
assert src.count(fix)==1
for name,version in (
    ("fixed",src),
    ("old",src.replace(fix,"")),
):
    assert version.count(hook)==1
    (folder/("race_"+name+".c")).write_text(version.replace(hook,instrumented))
PYTEST
for variant in fixed old; do
    # shellcheck disable=SC2086
    "$CC" $COMMON -DNP08_H05_PHASE_RACE_TEST $STUB -I experiments/np08 \
        $MODELS "$tmp/race_$variant.c" "$SDK" "$TEST" \
        -o "$tmp/race_$variant"
done
"$tmp/race_fixed" --phase-race > "$tmp/race_fixed.log"
grep -Fq 'H05-RACE: ERROR_PUBLISHED_BEFORE_ZERO_LEASES_NO_UNREGISTER_PASS' \
    "$tmp/race_fixed.log"
if "$tmp/race_old" --phase-race > "$tmp/race_old.log" 2>&1; then
    echo 'H05 FAIL: accepted the former phase-before-lease race' >&2
    exit 1
fi
if ! grep -Eq 'FAIL .*h05_held_sdk_host[.]c:' "$tmp/race_old.log"; then
    echo 'H05 FAIL: race mutation rejected without the H05-specific check' >&2
    exit 1
fi
echo 'H05 RACE CONTROL: fixed PASS, pre-fix source FAIL (premature SDK unregister)'

"$CC" --analyze -std=c11 -Wall -Wextra -Werror -pedantic -pthread \
   -I experiments/np08/tests/stubs -o "$tmp/h05.plist" "$TEST"
echo 'H05 STATIC ANALYZER: PASS'
if grep -Eq 'esp_http_client|esp_wifi|espefuse|erase_flash|nvs_set|esp_ota' "$TEST"; then
    echo 'H05 forbidden external API reference' >&2
    exit 1
fi
sh experiments/np09/tests/run_h05_validator.sh
echo 'NP09_H05_HOST_PASS: 11 pthread runs, 2 negative mutations, race test, ASan/UBSan, analyzer, transcript validator gate'
