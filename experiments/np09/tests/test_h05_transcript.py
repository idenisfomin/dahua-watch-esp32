"""H05 transcript-validator negative oracle.

Expectations come from docs/NP09_H05_VALIDATOR_ORACLE_20261108.md and were
frozen before the validator was rewritten. The corpus is built from the
golden 16-line transcript in fixtures/, not from the validator's own tables.

  python3 -m unittest test_h05_transcript        # strict validator must pass
  python3 test_h05_transcript.py --report        # list deviations for any validator
  H05_VALIDATOR=legacy_validate_h05_v1.py python3 test_h05_transcript.py --report
"""
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
FIXTURE = HERE / "fixtures" / "h05_hil_20261108_np09h05_lines.txt"


def load_validator():
    spec = os.environ.get("H05_VALIDATOR", str(HERE.parent / "validate_h05.py"))
    path = Path(spec)
    if not path.is_absolute():
        path = HERE / path
    mod_spec = importlib.util.spec_from_file_location("h05_validator_under_test", path)
    mod = importlib.util.module_from_spec(mod_spec)
    mod_spec.loader.exec_module(mod)
    return mod, path


def golden():
    lines = FIXTURE.read_text().splitlines()
    assert len(lines) == 16, "fixture must be the 16 NP09H05 lines"
    return lines


def with_eol(lines, eol="\n"):
    return [line + eol for line in lines]


def replace(lines, idx, old, new):
    out = list(lines)
    assert old in out[idx], (idx, old, out[idx])
    out[idx] = out[idx].replace(old, new)
    return out


def quarantine(g):
    q = list(g)
    q[10] = "NP09H05|EVENT|name=producer_done|result=5"
    q[13] = "NP09H05|EVENT|name=teardown_final|status=5|phase=6"
    q[14] = "NP09H05|EVENT|name=quarantined|status=ok"
    q[15] = ("NP09H05|END|result=pass|sdk_entered=1|leases_at_stop=1"
             "|teardown_wait=6|producer=5|phase=6")
    del q[12]  # no dispatch on the error path
    return q


NOISE_PRE = ["ESP-ROM:esp32s3-20210327", "rst:0x1 (POWERON),boot:0x8 (SPI_FAST_FLASH_BOOT)",
             "I (260) main_task: Calling app_main()"]
NOISE_POST = ["I (320) main_task: Returned from app_main()"]
EV = range(1, 15)  # indices of EVENT lines in the golden transcript


def corpus():
    """Yield (case_id, expect_accept, lines_with_terminators)."""
    g = golden()
    yield "P01", True, with_eol(g)
    yield "P02", True, with_eol(NOISE_PRE + g + NOISE_POST)
    yield "P03", True, with_eol(g, "\r\n")
    yield "P04", True, with_eol(quarantine(g))

    yield "N01a:empty", False, []
    yield "N01b:begin_only", False, with_eol(g[:1])
    yield "N01c:no_end", False, with_eol(g[:-1])
    yield "N01d:truncated_mid_line", False, with_eol(g[:-1]) + [g[-1][:30]]

    for i in EV:
        yield f"N02:drop[{i}]", False, with_eol(g[:i] + g[i + 1:])
        yield f"N03:dup[{i}]", False, with_eol(g[:i + 1] + g[i:])
    for i in range(1, 14):
        s = list(g)
        s[i], s[i + 1] = s[i + 1], s[i]
        yield f"N04:swap[{i},{i + 1}]", False, with_eol(s)
    s = list(g); s[0], s[1] = s[1], s[0]
    yield "N04:swap[begin,first]", False, with_eol(s)
    s = list(g); s[14], s[15] = s[15], s[14]
    yield "N04:swap[last,end]", False, with_eol(s)

    for v in (0, 1, 2, 3, 4, 5, 7, 8, 9, 99):
        yield f"N05:final_status={v}", False, with_eol(replace(g, 13, "status=6", f"status={v}"))
    for v in (0, 1, 2, 3, 4, 6, 7, 9, 99):
        yield f"N05:final_phase={v}", False, with_eol(replace(g, 13, "phase=5", f"phase={v}"))

    for v in (0, 1, 2, 4, 5, 6):
        yield f"N06:stop_phase={v}", False, with_eol(replace(g, 5, "phase=3", f"phase={v}"))
    for idx, name, bad in ((4, "lease_held", (0, 2)), (6, "teardown1", (0, 2)),
                           (11, "lease_released", (1, 2))):
        good = g[idx].split("leases=")[1].split("|")[0]
        for v in bad:
            yield f"N06:{name}_leases={v}", False, with_eol(
                replace(g, idx, f"leases={good}", f"leases={v}"))

    for v in (0, 4, 6):
        yield f"N07:repeat_count={v}", False, with_eol(replace(g, 7, "count=5", f"count={v}"))
    yield "N07:repeat_status_ok", False, with_eol(replace(g, 7, "status=wait", "status=ok"))
    yield "N07:teardown1_status_ok", False, with_eol(replace(g, 6, "status=wait", "status=ok"))

    for v in ("ok", "wait", "fail"):
        yield f"N08:post_after_stop={v}", False, with_eol(replace(g, 8, "status=blocked", f"status={v}"))

    for v in (1, 2, 3, 4, 6, 7):
        yield f"N09:producer_done={v}", False, with_eol(replace(g, 10, "result=0", f"result={v}"))
    for v in (1, 5):
        yield f"N09:end_producer={v}", False, with_eol(replace(g, 15, "producer=0", f"producer={v}"))

    for v in (0, 1, 3, 5, 6):
        yield f"N10:dispatch_status={v}", False, with_eol(replace(g, 12, "status=2", f"status={v}"))
    for v in (1, 2):
        yield f"N10:dispatch_hits={v}", False, with_eol(replace(g, 12, "hits=0", f"hits={v}"))
    q = quarantine(g)
    q.insert(12, g[12])
    yield "N10:dispatch_in_quarantine", False, with_eol(q)

    yield "N11:retired_with_R5", False, with_eol(
        replace(quarantine(g), 13, "name=quarantined", "name=retired"))
    yield "N11:quarantined_with_R0", False, with_eol(
        replace(g, 14, "name=retired", "name=quarantined"))

    yield "N12:end_fail", False, with_eol(g[:15] + ["NP09H05|END|result=fail"])
    yield "N12:end_fail_reason", False, with_eol(
        g[:15] + ["NP09H05|END|result=fail|reason=sdk_gate_timeout"])
    yield "N12:end_extra_field", False, with_eol(g[:15] + [g[15] + "|extra=1"])
    end_keys = g[15].split("|")[2:]
    for k in range(len(end_keys)):
        yield f"N12:end_missing_field[{k}]", False, with_eol(
            g[:15] + ["|".join(g[15].split("|")[:2] + end_keys[:k] + end_keys[k + 1:])])
    swapped = list(end_keys); swapped[0], swapped[1] = swapped[1], swapped[0]
    yield "N12:end_field_order", False, with_eol(
        g[:15] + ["|".join(g[15].split("|")[:2] + swapped)])

    for i in range(16):
        yield f"N13:unknown_field[{i}]", False, with_eol(replace(g, i, g[i], g[i] + "|x=1"))
    yield "N13:duplicate_key", False, with_eol(replace(g, 1, "status=ok", "status=ok|status=ok"))
    yield "N13:renamed_key", False, with_eol(replace(g, 1, "status=ok", "stat=ok"))
    yield "N13:unknown_event", False, with_eol(g[:5] + ["NP09H05|EVENT|name=surprise|status=ok"] + g[5:])

    yield "N14:second_begin", False, with_eol(g[:1] + g)
    yield "N14:second_end", False, with_eol(g + g[15:])
    yield "N14:event_after_end", False, with_eol(g + [g[1]])
    yield "N14:begin_after_end", False, with_eol(g + [g[0]])

    for i in range(16):
        yield f"N15:log_prefix[{i}]", False, with_eol(replace(g, i, g[i], "I (123) foo: " + g[i]))
    for i in range(16):
        # complete valid transcript plus one extra glued/forged copy of a record
        yield f"N15:stray_extra[{i}]", False, with_eol(
            g[:i + 1] + ["I (123) foo: " + g[i]] + g[i + 1:])
    yield "N15:stray_mention", False, with_eol(g[:8] + ["see NP09H05 notes"] + g[8:])
    yield "N15:stray_after_end", False, with_eol(g + ["x NP09H05|END|result=pass"])
    yield "N15:ansi_prefix", False, with_eol(replace(g, 3, g[3], "\x1b[0;32m" + g[3]))
    yield "N15:cr_glued", False, with_eol(g[:3] + ["junk\r" + g[3]] + g[4:])

    for pos in (3, 8, 14):
        yield f"N16:fail_event_at[{pos}]", False, with_eol(
            g[:pos] + ["NP09H05|EVENT|name=lease_check|leases=2|status=fail"] + g[pos:])

    faults = ("Guru Meditation Error: Core  1 panic'ed (LoadProhibited)",
              "abort() was called at PC 0x400d1234 on core 0",
              "assert failed: foo bar.c:12",
              "Backtrace: 0x4008f2a1:0x3ffb1e50",
              "rst:0x3 (SW_RESET),boot:0x8 (SPI_FAST_FLASH_BOOT)",
              "ESP-ROM:esp32s3-20210327",
              "I (999) main_task: Calling app_main()")
    for n, text in enumerate(faults):
        yield f"N17:fault_mid_run[{n}]", False, with_eol(g[:8] + [text] + g[8:])
    yield "N17:fault_after_end", False, with_eol(g + [faults[0]])

    base5 = g[5]
    yield "N18:trailing_space", False, with_eol(replace(g, 5, base5, base5 + " "))
    yield "N18:trailing_tab", False, with_eol(replace(g, 5, base5, base5 + "\t"))
    yield "N18:leading_zero", False, with_eol(replace(g, 5, "phase=3", "phase=03"))
    yield "N18:plus_sign", False, with_eol(replace(g, 5, "phase=3", "phase=+3"))
    yield "N18:float", False, with_eol(replace(g, 5, "phase=3", "phase=3.0"))
    yield "N18:uppercase_value", False, with_eol(replace(g, 1, "status=ok", "status=OK"))
    yield "N18:space_in_prefix", False, with_eol(replace(g, 1, "NP09H05|EVENT", "NP09H05 |EVENT"))
    yield "N18:begin_v01", False, with_eol(replace(g, 0, "v=1", "v=01"))

    yield "N19:non_ascii", False, with_eol(replace(g, 1, "name=init", "name=inít"))
    yield "N19:nul_byte", False, with_eol(replace(g, 1, "status=ok", "status=ok\x00"))
    yield "N19:control_char", False, with_eol(replace(g, 1, "status=ok", "status=\x07ok"))

    yield "N20:end_sdk_entered_0", False, with_eol(replace(g, 15, "sdk_entered=1", "sdk_entered=0"))
    for v in (0, 2):
        yield f"N20:end_leases_at_stop={v}", False, with_eol(
            replace(g, 15, "leases_at_stop=1", f"leases_at_stop={v}"))
    for v in (0, 5, 7):
        yield f"N20:end_teardown_wait={v}", False, with_eol(
            replace(g, 15, "teardown_wait=6", f"teardown_wait={v}"))
    yield "N20:end_phase_mismatch", False, with_eol(replace(g, 15, "phase=5", "phase=6"))

    for i in range(16):
        parts = g[i].split("|")
        for j in range(2, len(parts) - 1):
            swapped = parts[:j] + [parts[j + 1], parts[j]] + parts[j + 2:]
            yield f"N22:field_swap[{i},{j}]", False, with_eol(g[:i] + ["|".join(swapped)] + g[i + 1:])

    yield "N21:begin_v2", False, with_eol(replace(g, 0, "v=1", "v=2"))
    yield "N21:begin_mode", False, with_eol(replace(g, 0, "real_sdk_witness", "host_model"))
    yield "N21:begin_sdk", False, with_eol(replace(g, 0, "sdk=5.5.6", "sdk=5.5.5"))


def deviations(validate):
    """Return [(case_id, expect_accept, accepted)] where verdict != expectation."""
    out = []
    for case_id, expect, lines in corpus():
        ok, _ = validate(lines)
        if bool(ok) != expect:
            out.append((case_id, expect, bool(ok)))
    return out


class H05CorpusTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mod, cls.path = load_validator()

    def test_corpus(self):
        for case_id, expect, lines in corpus():
            with self.subTest(case=case_id):
                ok, report = self.mod.validate(lines)
                self.assertEqual(bool(ok), expect, "\n".join(report))


class H05CliTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mod, cls.path = load_validator()

    def run_cli(self, text, *extra):
        with tempfile.NamedTemporaryFile("w", suffix=".log", delete=False) as f:
            f.write(text)
            name = f.name
        try:
            return subprocess.run([sys.executable, "-I", str(self.path), name, *extra],
                                  capture_output=True, text=True)
        finally:
            os.unlink(name)

    def test_cli_pass_reports_provenance_and_exit_zero(self):
        r = self.run_cli("\n".join(golden()) + "\n")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("NP09_H05_TRANSCRIPT_SCHEMA_OK", r.stdout)
        self.assertIn("provenance=NOT_ESTABLISHED", r.stdout)
        self.assertIn("path=success", r.stdout)

    def test_cli_quarantine_path_labelled(self):
        r = self.run_cli("\n".join(quarantine(golden())) + "\n")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("path=quarantine", r.stdout)

    def test_cli_fail_exit_one(self):
        r = self.run_cli("\n".join(golden()[:-1]) + "\n")
        self.assertEqual(r.returncode, 1)
        self.assertIn("NP09_H05_TRANSCRIPT_SCHEMA_FAIL", r.stdout)
        self.assertIn("provenance=NOT_ESTABLISHED", r.stdout)

    def test_cli_missing_file_exit_two(self):
        r = subprocess.run([sys.executable, "-I", str(self.path), "/nonexistent/h05.log"],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)

    def test_cli_elf_prefix_must_match_banner(self):
        banner = "I (164) app_init: ELF file SHA256:  0fe4a5547...\n"
        text = banner + "\n".join(golden()) + "\n"
        ok = self.run_cli(text, "--expect-elf-sha-prefix", "0fe4a5547")
        self.assertEqual(ok.returncode, 0, ok.stdout)
        bad = self.run_cli(text, "--expect-elf-sha-prefix", "deadbeef0")
        self.assertEqual(bad.returncode, 1)
        absent = self.run_cli("\n".join(golden()) + "\n", "--expect-elf-sha-prefix", "0fe4a5547")
        self.assertEqual(absent.returncode, 1)

    def test_cli_non_ascii_bytes_rejected(self):
        with tempfile.NamedTemporaryFile("wb", suffix=".log", delete=False) as f:
            f.write(("\n".join(golden()) + "\n").encode().replace(b"init", b"in\xffit"))
            name = f.name
        try:
            r = subprocess.run([sys.executable, "-I", str(self.path), name],
                               capture_output=True, text=True)
        finally:
            os.unlink(name)
        self.assertEqual(r.returncode, 1)


if __name__ == "__main__":
    if "--report" in sys.argv:
        mod, path = load_validator()
        bad = deviations(mod.validate)
        total = sum(1 for _ in corpus())
        print(f"validator={path.name} cases={total} deviations={len(bad)}")
        for case_id, expect, accepted in bad:
            what = "ACCEPTED_WRONGLY" if accepted else "REJECTED_WRONGLY"
            print(f"  {what} {case_id}")
        classes = sorted({c.split(":")[0] for c, e, a in bad if a and not e})
        print("wrongly_accepted_classes=" + ",".join(classes))
        sys.exit(1 if bad else 0)
    unittest.main()
