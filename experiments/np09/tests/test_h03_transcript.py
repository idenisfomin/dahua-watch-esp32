#!/usr/bin/env python3
"""Independent tests against frozen NP09/H03 expected serial events."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from validate_h03 import EXPECTED, H03TranscriptError, validate_file, validate_text

LINES = [
    "NP09H03|BEGIN|v=1|mode=late_producer|sdk=5.5.6",
    "NP09H03|EVENT|name=open|status=ok",
    "NP09H03|EVENT|name=dispatch|status=ok|hits=1",
    "NP09H03|EVENT|name=worker_ready|status=ok",
    "NP09H03|EVENT|name=park|status=ok",
    "NP09H03|EVENT|name=stop|status=ok",
    "NP09H03|EVENT|name=late_stop|status=blocked|hits=1",
    "NP09H03|EVENT|name=retire|status=retired",
    "NP09H03|EVENT|name=late_retire|status=blocked|hits=1",
    "NP09H03|END|result=pass|hits=1",
]


def capture(lines=LINES):
    return "\n".join(lines) + "\n"


class H03OracleTests(unittest.TestCase):
    def reject(self, lines):
        with self.assertRaises(H03TranscriptError):
            validate_text(capture(lines))

    def test_complete(self):
        self.assertIsNone(validate_text(capture()))
        self.assertEqual(len(EXPECTED), 10)

    def test_boot_noise(self):
        self.assertIsNone(validate_text("ROM boot junk\n" + capture() + "boot after\n"))

    def test_truncated_every_line(self):
        for n in range(len(LINES)):
            with self.subTest(n=n):
                self.reject(LINES[:n] + LINES[n + 1:])

    def test_duplicate_each_line(self):
        for n in range(len(LINES)):
            with self.subTest(n=n):
                self.reject(LINES[:n + 1] + [LINES[n]] + LINES[n + 1:])

    def test_swap_order(self):
        for n in range(len(LINES) - 1):
            with self.subTest(n=n):
                lines=LINES[:]
                lines[n], lines[n+1] = lines[n+1], lines[n]
                self.reject(lines)

    def test_all_status_fail_rejected(self):
        for n, line in enumerate(LINES):
            if "status=" in line:
                changed=LINES[:]
                changed[n]=line.replace("status=ok", "status=fail").replace(
                    "status=blocked", "status=ok").replace("status=retired", "status=ok")
                self.reject(changed)

    def test_false_callback(self):
        for n in (2,6,8,9):
            changed=LINES[:]
            changed[n]=changed[n].replace("hits=1", "hits=2")
            self.reject(changed)

    def test_duplicate_field(self):
        changed=LINES[:]
        changed[6]+="|hits=1"
        self.reject(changed)

    def test_early_worker(self):
        changed=LINES[:]
        changed[3],changed[5]=changed[5],changed[3]
        self.reject(changed)

    def test_late_after_retire_missing(self):
        self.reject(LINES[:8]+LINES[9:])

    def test_wrong_mode_version(self):
        for before,after in [("v=1","v=2"),("late_producer","single_loop"),
                             ("5.5.6","6.0")]:
            changed=LINES[:]
            changed[0]=changed[0].replace(before,after)
            self.reject(changed)

    def test_malformed(self):
        for extra in ("|bad", "|", "|x-y=1", "|hits="):
            changed=LINES[:]
            changed[3]+=extra
            self.reject(changed)

    def test_oversized_line(self):
        self.reject([LINES[0]+"x"*320]+LINES[1:])

    def test_file_invalid_utf8(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"log"
            p.write_bytes(b"\xff")
            with self.assertRaises(UnicodeError):
                validate_file(p)

    def test_file_oversized(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"log"
            p.write_bytes(b"z"*65537)
            with self.assertRaises(H03TranscriptError):
                validate_file(p)

    def test_file_complete(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"log"
            p.write_text(capture(),encoding="utf-8")
            validate_file(p)

    def test_no_false_positive_for_post_fail(self):
        changed=LINES[:]
        changed[6]="NP09H03|EVENT|name=late_stop|status=fail|hits=1"
        self.reject(changed)

    def test_no_false_positive_second_run(self):
        with self.assertRaises(H03TranscriptError):
            validate_text(capture()+capture())

    def test_misleading_end(self):
        changed=LINES[:]
        changed[-1]="NP09H03|END|result=fail|hits=1"
        self.reject(changed)


if __name__=="__main__":
    unittest.main()
