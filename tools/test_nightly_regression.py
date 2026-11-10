"""Host-only unit tests for the overnight general regression orchestrator."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nightly_regression as night


class TestGeneralNightly(unittest.TestCase):
    def test_only_explicit_host_suite_commands(self):
        night.validate_plan()
        names = [job.key for job in (*night.general_jobs(),
                                    night.autopilot_job(), *night.build_jobs())]
        self.assertEqual(names[:9], [f"NP{i:02d}" for i in range(1, 10)])
        self.assertEqual(names[9:], [
            "TGCM", "S3_AUTOPILOT", "NP09_IDF_COMPILE_ONLY",
            "S3_DIAGNOSTIC_BUILD",
        ])
        self.assertTrue(all(job.max_seconds <= 1200 for job in
                            (*night.general_jobs(), night.autopilot_job(),
                             *night.build_jobs())))

    def test_fixed_duration_and_intervals(self):
        self.assertEqual(night.DURATION_DEFAULT_MINUTES, 150)
        self.assertEqual(night.CYCLE_SECONDS, 900)

    def test_build_commands_do_not_flash(self):
        for job in night.build_jobs():
            command = " ".join(job.argv).lower()
            self.assertIn("build size", command)
            self.assertIn("esp-idf-v5.5.6/export.sh", command)
            self.assertNotIn("idf.py flash", command)
            self.assertNotIn("erase", command)
            self.assertNotIn("espefuse", command)

    def test_atomic_report_schema_is_not_hil(self):
        prior_base = night.BASE
        with tempfile.TemporaryDirectory(prefix="night-runner-test-") as td:
            try:
                night.BASE = Path(td)
                session = night.Nightly(150, "test-only-pin")
                session.persist()
                report = json.loads((session.path / "status.json").read_text())
                self.assertEqual(report["hil"], "NOT_RUN")
                self.assertFalse(report["hardware_modified"])
                self.assertEqual(report["status"], "RUNNING")
                self.assertEqual(report["duration_seconds"], 9000)
                self.assertTrue((night.BASE / "latest.json").exists())
                (session.path / "STOP").touch()
                self.assertTrue(session.stop())
            finally:
                night.BASE = prior_base


if __name__ == "__main__":
    unittest.main()
