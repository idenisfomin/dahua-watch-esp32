#!/bin/sh
# H05 transcript-validator gate. No ESP32, no network, no flashing.
set -eu
cd "$(dirname "$0")/.."
tmp="$(mktemp -d "${TMPDIR:-/tmp}/np09-h05v.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

python3 -m py_compile validate_h05.py tests/test_h05_transcript.py
python3 -m unittest discover -s tests -p 'test_h05_transcript.py' -q
python3 -I tests/test_h05_transcript.py --report | tee "$tmp/new.txt"
grep -q 'deviations=0$' "$tmp/new.txt"
echo 'H05 VALIDATOR: strict corpus PASS (no deviations)'

# Frozen pre-audit validator must be byte-identical to the committed original
# (skipped, not failed, if the commit is unavailable in a shallow clone).
if git cat-file -e df3b54f:experiments/np09/validate_h05.py 2>/dev/null; then
    want="$(git show df3b54f:experiments/np09/validate_h05.py | shasum -a 256 | cut -d' ' -f1)"
    have="$(shasum -a 256 tests/legacy_validate_h05_v1.py | cut -d' ' -f1)"
    [ "$want" = "$have" ] || { echo 'H05 FAIL: legacy copy differs from df3b54f' >&2; exit 1; }
    echo 'H05 LEGACY COPY: byte-identical to df3b54f'
else
    echo 'H05 LEGACY COPY: df3b54f unavailable, identity check NOT RUN'
fi

# Sensitivity control: the same corpus must expose the legacy validator.
if H05_VALIDATOR=legacy_validate_h05_v1.py python3 -I tests/test_h05_transcript.py --report \
        > "$tmp/legacy.txt"; then
    echo 'H05 FAIL: corpus did not expose the legacy validator' >&2; exit 1
fi
head -1 "$tmp/legacy.txt"
grep -q 'ACCEPTED_WRONGLY N04:swap\[4,5\]' "$tmp/legacy.txt"
grep -q 'ACCEPTED_WRONGLY N05:final_status=99' "$tmp/legacy.txt"
! grep -q REJECTED_WRONGLY "$tmp/legacy.txt"
echo 'H05 LEGACY SENSITIVITY: legacy accepts swapped lease_held/stop and status=99 (as measured)'

# Mutation control: every listed edit of the new validator must be caught.
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
src = Path("validate_h05.py").read_text()
mutants = {
    "value_check_removed": ('            if value not in allowed:', '            if False:'),
    "key_order_ignored": ('        if keys != want:', '        if sorted(keys) != sorted(want):'),
    "end_position_ignored": ('    if kinds and kinds[-1] != "END":', '    if False:'),
    "fault_scan_removed": ('            if FAULT_RE.search(line):', '            if False:'),
    "stray_prefix_ignored": ('        elif "NP09H05" in line:', '        elif False:'),
    "path_consistency_removed": ('            if final[0][3].get("status") != PATHS[path][2]:', '            if False:'),
    "sequence_check_removed": ('        if names != expected:', '        if False:'),
}
for name, (old, new) in mutants.items():
    assert src.count(old) == 1, (name, src.count(old))
    Path(sys.argv[1], f"mutant_{name}.py").write_text(src.replace(old, new))
print(len(mutants))
PY
for m in "$tmp"/mutant_*.py; do
    if H05_VALIDATOR="$m" python3 -I tests/test_h05_transcript.py --report >/dev/null; then
        echo "H05 FAIL: validator mutation survived: $(basename "$m")" >&2; exit 1
    fi
    echo "H05 VALIDATOR MUTATION KILLED: $(basename "$m" .py | sed 's/^mutant_//')"
done

python3 -I validate_h05.py tests/fixtures/h05_hil_20261108_np09h05_lines.txt | tee "$tmp/golden.txt"
grep -q 'NP09_H05_TRANSCRIPT_SCHEMA_OK path=success provenance=NOT_ESTABLISHED' "$tmp/golden.txt"
echo 'NP09_H05_VALIDATOR_GATE_PASS (text form only; hardware provenance NOT_ESTABLISHED)'
