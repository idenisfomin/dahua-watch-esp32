#!/usr/bin/env python3
"""Negative controls: copy parser/tests to temp; never alter committed tests."""
from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

BASE = Path(__file__).resolve().parents[1]
PARSER = (BASE / "validate_transcript.py").read_text(encoding="utf-8")
TESTS = BASE / "tests" / "test_transcript.py"

MUTANTS = {
    "record_count": (
        "if len(frames) != 10:",
        "if len(frames) > 100:",
        "test_r29_no_false_positive_with_trailing_late_event",
    ),
    "event_order": (
        'if fields["name"] != expected:',
        "if False:",
        "test_p08_out_of_order",
    ),
    "heap_consistency": (
        'if metrics["largest_internal"] > metrics["heap_internal"]:',
        "if False:",
        "test_p18_heap_numeric_relationship",
    ),
    "end_success": (
        'if fields != {"result": "pass", "hits": "1"}:',
        "if False:",
        "test_p12_failed_end",
    ),
}


def main() -> int:
    for label, (old, new, required_oracle) in MUTANTS.items():
        if PARSER.count(old) != 1:
            print(f"MUTATION_SETUP_ERROR {label}: source pattern missing", file=sys.stderr)
            return 1
        with tempfile.TemporaryDirectory(prefix="np09-mut-") as temp:
            root=Path(temp)
            (root/"tests").mkdir()
            (root/"validate_transcript.py").write_text(
                PARSER.replace(old,new), encoding="utf-8"
            )
            shutil.copyfile(TESTS,root/"tests"/"test_transcript.py")
            proc=subprocess.run([
                sys.executable,"-m","unittest","discover",
                "-s",str(root/"tests"),"-p","test_transcript.py","-q"
            ],text=True,capture_output=True,timeout=20,check=False)
            if proc.returncode==0 or required_oracle not in proc.stderr:
                print(f"MUTATION_UNDETECTED {label} oracle={required_oracle}",
                      file=sys.stderr)
                print(proc.stderr[-1500:],file=sys.stderr)
                return 1
            print(f"MUTATION_DETECTED {label}: {required_oracle}")
    print("NP09_NEGATIVE_CONTROLS=PASS_4")
    return 0


if __name__=="__main__":
    raise SystemExit(main())
