#!/usr/bin/env python3
"""TGCM9 independent fault oracle against the host-only implementation."""
from __future__ import annotations

import io
import json
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tgcm9_power_cut_model as m


class TGCM9CrashOracle(unittest.TestCase):
    def assert_blocked(self, result, diagnostic):
        self.assertEqual(result["diagnostic"], diagnostic)
        self.assertEqual(result["policy"], "STOPPED")
        self.assertEqual(result["poll"], "NO_POLL")
        self.assertEqual(result["delete"], "NO_DELETE")
        self.assertEqual(result["ack"], "NO_ACK")
        self.assertEqual(result["release"], "BLOCKED")
        self.assertEqual(result["evidence"], "SYNTHETIC_ONLY")

    def test_P901_boot_baseline(self):
        self.assert_blocked(m.simulate(cut_after=0), "MODEL_MATCH")

    def test_P902_cut_before_stop(self):
        self.assert_blocked(m.simulate(cut_after=0), "MODEL_MATCH")

    def test_P902_stop_not_durable(self):
        self.assert_blocked(m.simulate(cut_after=2, stopped_durable=False),
                            "STOP_NOT_DURABLE")

    def test_P903_cut_after_prepare(self):
        self.assert_blocked(m.simulate(cut_after=2), "PENDING_UNRESOLVED_MODEL")

    def test_P903_cut_after_readback(self):
        self.assert_blocked(m.simulate(cut_after=3), "PENDING_UNRESOLVED_MODEL")

    def test_P904_cut_after_floor_advance(self):
        self.assert_blocked(m.simulate(cut_after=4), "ROLLBACK_DETECTED_MODEL")

    def test_P905_finalized_but_stopped(self):
        self.assert_blocked(m.simulate(cut_after=5), "MODEL_MATCH")

    def test_P905_reopened_but_stopped(self):
        self.assert_blocked(m.simulate(cut_after=6), "MODEL_MATCH")

    def test_P906_counter_jump_two(self):
        self.assert_blocked(m.simulate(cut_after=6, counter_increment=2),
                            "FLOOR_DIVERGENCE_MODEL")

    def test_P906_counter_jump_three(self):
        self.assert_blocked(m.simulate(cut_after=4, counter_increment=3),
                            "FLOOR_DIVERGENCE_MODEL")

    def test_P907_older_authenticated_flash_state(self):
        state = m.SyntheticState(committed_generation=3, floor_generation=5)
        self.assert_blocked(m.recovery(state), "ROLLBACK_DETECTED_MODEL")

    def test_P907_newer_state_than_floor(self):
        state = m.SyntheticState(committed_generation=6, floor_generation=5)
        self.assert_blocked(m.recovery(state), "UNANCHORED_FUTURE_MODEL")

    def test_P908_replay_snapshot_and_mock_floor(self):
        self.assert_blocked(m.recovery(m.SyntheticState(5, 5)), "MODEL_MATCH")
        self.assert_blocked(m.recovery(m.SyntheticState(2, 2)), "MODEL_MATCH")

    def test_P909_corrupt_snapshot(self):
        self.assert_blocked(m.simulate(auth_ok=False), "AUTH_FAILURE_MODEL")

    def test_P909_unavailable_floor(self):
        self.assert_blocked(m.simulate(floor_available=False), "FLOOR_UNAVAILABLE_MODEL")

    def test_P909_unverified_floor(self):
        self.assert_blocked(m.simulate(floor_auth_ok=False), "FLOOR_UNVERIFIED_MODEL")

    def test_P910_matrix_all_stopped(self):
        report = m.run_fault_matrix()
        self.assertEqual(report["cases"], 168)
        self.assertEqual(report["violations"], 0)
        self.assertEqual(report["release"], "BLOCKED")
        self.assertEqual(sum(report["outcomes"].values()), report["cases"])

    def test_P910_every_cut_and_counter_stopped(self):
        for cut in range(7):
            for jump in (1, 2, 3):
                result = m.simulate(initial=100, cut_after=cut, counter_increment=jump)
                self.assertEqual(result["release"], "BLOCKED")
                self.assertEqual(result["delete"], "NO_DELETE")

    def test_P911_boolean_generation(self):
        self.assert_blocked(m.simulate(initial=True), "INVALID_INPUT")

    def test_P911_negative_generation(self):
        self.assert_blocked(m.simulate(initial=-1), "INVALID_INPUT")

    def test_P911_overflow_generation(self):
        self.assert_blocked(m.simulate(initial=m.MAX_GENERATION), "INVALID_INPUT")

    def test_P911_invalid_cut_range(self):
        self.assert_blocked(m.simulate(cut_after=7), "INVALID_INPUT")

    def test_P911_invalid_counter_step(self):
        self.assert_blocked(m.simulate(counter_increment=0), "INVALID_INPUT")

    def test_P911_invalid_auth_type(self):
        self.assert_blocked(m.simulate(auth_ok="true"), "INVALID_INPUT")

    def test_P911_missing_committed_generation(self):
        self.assert_blocked(m.recovery(m.SyntheticState(None, 5)), "INVALID_INPUT")

    def test_P911_inconsistent_pending_durable(self):
        self.assert_blocked(m.recovery(m.SyntheticState(5, 5, pending_durable=True)),
                            "INVALID_INPUT")

    def test_P911_invalid_state_generation(self):
        self.assert_blocked(m.recovery(m.SyntheticState(5, True)), "INVALID_INPUT")

    def test_P911_invalid_pending_generation(self):
        self.assert_blocked(m.recovery(m.SyntheticState(5, 5, pending_generation=4)),
                            "INVALID_INPUT")

    def test_P911_invalid_state_bool(self):
        self.assert_blocked(m.recovery(m.SyntheticState(5, 5, stop_durable="yes")),
                            "INVALID_INPUT")

    def test_P911_invalid_state_type(self):
        self.assert_blocked(m.recovery({"fake": True}), "INVALID_INPUT")

    def test_P912_require_release_exit3(self):
        output = io.StringIO()
        with redirect_stdout(output):
            exit_code = m.main(["--require-release", "--json"])
        self.assertEqual(exit_code, 3)
        self.assertEqual(json.loads(output.getvalue())["release"], "BLOCKED")

    def test_P912_default_cli_exit0_not_admission(self):
        output = io.StringIO()
        with redirect_stdout(output):
            exit_code = m.main(["--json"])
        self.assertEqual(exit_code, 0)
        parsed = json.loads(output.getvalue())
        self.assertEqual(parsed["release"], "BLOCKED")
        self.assertEqual(parsed["violations"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
