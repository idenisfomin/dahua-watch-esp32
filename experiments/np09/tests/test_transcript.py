#!/usr/bin/env python3
"""P01-P22: independent synthetic-log oracle, not HIL attestation."""
from __future__ import annotations

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from validate_transcript import (
    TranscriptError, main, validate_file, validate_text,
)

# INDEPENDENT synthetic fixture written from the frozen NP09 log contract.
# Never present this file or its strings as a real ESP32 serial capture.
LINES = [
    "NP09|BEGIN|v=1|run=single_loop|sdk=5.5.6",
    "NP09|METRIC|stage=before|heap_internal=200000|heap_total=300000|"
    "heap_min_total=290000|largest_internal=150000|stack_free=2700",
    "NP09|EVENT|name=open|status=ok",
    "NP09|EVENT|name=post|status=ok",
    "NP09|EVENT|name=dispatch|status=ok|hits=1|callback_owner=1",
    "NP09|EVENT|name=park|status=ok",
    "NP09|EVENT|name=stop|status=ok",
    "NP09|EVENT|name=retire|status=retired",
    "NP09|METRIC|stage=after|heap_internal=199000|heap_total=299000|"
    "heap_min_total=280000|largest_internal=149000|stack_free=2400",
    "NP09|END|result=pass|hits=1",
]


def text(lines: list[str] | None = None) -> str:
    return "\n".join(LINES if lines is None else lines) + "\n"


class Oracle(unittest.TestCase):
    def reject(self, lines: list[str]) -> None:
        with self.assertRaises(TranscriptError):
            validate_text(text(lines))

    def test_p01_complete_synthetic(self):
        self.assertIsNone(validate_text(text()))

    def test_p02_missing_begin(self):
        self.reject(LINES[1:])

    def test_p03_duplicate_begin(self):
        self.reject([LINES[0], *LINES])

    def test_p04_version_mode_sdk(self):
        for old, new in [
            ("v=1", "v=2"),
            ("run=single_loop", "run=other"),
            ("sdk=5.5.6", "sdk=6.1"),
        ]:
            modified=LINES.copy()
            modified[0]=modified[0].replace(old,new)
            self.reject(modified)

    def test_p05_missing_field(self):
        changed=LINES.copy()
        changed[1]=changed[1].replace("|stack_free=2700","")
        self.reject(changed)

    def test_p06_duplicate_unknown_field(self):
        for extension in ("|heap_total=3", "|unknown=1"):
            changed=LINES.copy()
            changed[1]+=extension
            self.reject(changed)

    def test_p07_unknown_kind(self):
        changed=LINES.copy()
        changed[3]="NP09|HANDLER|name=post|status=ok"
        self.reject(changed)

    def test_p08_out_of_order(self):
        changed=LINES.copy()
        changed[2],changed[3]=changed[3],changed[2]
        self.reject(changed)

    def test_p09_missing_event(self):
        self.reject([*LINES[:4], *LINES[5:]])

    def test_p10_duplicate_event(self):
        self.reject([*LINES[:4], LINES[4], *LINES[4:]])

    def test_p11_missing_or_duplicate_end(self):
        self.reject(LINES[:-1])
        self.reject([*LINES,LINES[-1]])

    def test_p12_failed_end(self):
        changed=LINES.copy()
        changed[-1]=changed[-1].replace("pass","fail")
        self.reject(changed)

    def test_p13_bad_status(self):
        changed=LINES.copy()
        changed[2]=changed[2].replace("status=ok","status=fail")
        self.reject(changed)
        changed=LINES.copy()
        changed[7]=changed[7].replace("retired","ok")
        self.reject(changed)

    def test_p14_bad_callback_counts(self):
        for count in ("0","2"):
            changed=LINES.copy()
            changed[4]=changed[4].replace("hits=1",f"hits={count}")
            self.reject(changed)
            changed=LINES.copy()
            changed[-1]=changed[-1].replace("hits=1",f"hits={count}")
            self.reject(changed)

    def test_p15_callback_after_stop(self):
        changed=LINES.copy()
        changed[4],changed[6]=changed[6],changed[4]
        self.reject(changed)

    def test_p16_missing_or_repeated_metric(self):
        self.reject([*LINES[:8],*LINES[9:]])
        self.reject([*LINES[:8],LINES[8],*LINES[8:]])

    def test_p17_bad_heap_stack_values(self):
        for token in ("heap_internal=0","heap_internal=-1","stack_free=0",
                      "heap_total=NaN"):
            old=token.split("=")[0]
            changed=LINES.copy()
            changed[1]=changed[1].replace(
                f"{old}="+{"heap_internal":"200000",
                            "stack_free":"2700",
                            "heap_total":"300000"}[old],
                token,
            )
            self.reject(changed)

    def test_p18_heap_numeric_relationship(self):
        changed=LINES.copy()
        changed[1]=changed[1].replace("largest_internal=150000",
                                     "largest_internal=300000")
        self.reject(changed)
        changed=LINES.copy()
        changed[1]=changed[1].replace("heap_min_total=290000",
                                     "heap_min_total=400000")
        self.reject(changed)

    def test_p19_serial_boot_noise_allowed(self):
        self.assertIsNone(validate_text(
            "I (42) boot: NORMAL\n" + text() + "normal shutdown\n"
        ))

    def test_p20_invalid_run_and_malformed_frame(self):
        changed=LINES.copy()
        changed[0]=changed[0].replace("single_loop","forced")
        self.reject(changed)
        changed=LINES.copy()
        changed[0]+="|broken_no_equal"
        self.reject(changed)
        changed=LINES.copy()
        changed[2]+="x"*600
        self.reject(changed)

    def test_p21_two_runs(self):
        with self.assertRaises(TranscriptError):
            validate_text(text()+text())

    def test_p22_file_errors(self):
        with tempfile.TemporaryDirectory() as temp:
            invalid=Path(temp)/"invalid.bin"
            invalid.write_bytes(b"\xff\xfeNP09")
            with self.assertRaises(UnicodeError):
                validate_file(invalid)
            nonexistent=Path(temp)/"missing"
            with self.assertRaises(OSError):
                validate_file(nonexistent)
            huge=Path(temp)/"huge.log"
            huge.write_bytes(b"x"*(1024*1024+1))
            with self.assertRaises(TranscriptError):
                validate_file(huge)

    def test_r28_cli_reports_schema_not_hil(self):
        with tempfile.TemporaryDirectory() as temp:
            file=Path(temp)/"synthetic_NOT_HIL.txt"
            file.write_text(text(),encoding="utf-8")
            out=io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(main(["validate_transcript.py",str(file)]),0)
            self.assertEqual(
                out.getvalue().strip(),
                "TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)",
            )
            file.write_text(text(LINES[:-1]),encoding="utf-8")
            err=io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertNotEqual(main(["validate_transcript.py",str(file)]),0)
            self.assertIn("TRANSCRIPT_REJECTED",err.getvalue())

    def test_r29_no_false_positive_with_trailing_late_event(self):
        self.reject([*LINES,"NP09|EVENT|name=dispatch|status=ok|hits=1|callback_owner=1"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
