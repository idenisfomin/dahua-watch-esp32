#!/usr/bin/env python3
"""TGCM7 tests from pre-written F7-01..F7-10 oracle."""
from __future__ import annotations
import copy
import io
import json
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tgcm7_floor_decision as m


def scenario(**updates):
    value = {
        "source": "external_secure_element", "counter_provenance": True,
        "authenticated_binding": True, "online": False,
        "budget_known": True, "remaining_increments": 100,
        "snapshot_generation": 5, "floor_generation": 5,
        "release_requested": False,
    }
    value.update(updates)
    return value


class FloorOracleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.template = json.loads(m.CANDIDATES.read_text(encoding="utf-8"))

    def assert_diagnostic(self, expected, **kwargs):
        result = m.assess_synthetic(scenario(**kwargs))
        self.assertEqual(result["diagnostic"], expected)
        self.assertEqual(result["production"], "BLOCKED")
        self.assertEqual(result["network"], "DISABLED")
        self.assertEqual(result["admission"], "NEVER")

    def test_F701_flash(self):
        self.assert_diagnostic("REJECT_UNTRUSTED_SOURCE", source="flash_local")

    def test_F702_firmware_only(self):
        self.assert_diagnostic("REJECT_FIRMWARE_ONLY", source="firmware_efuse")

    def test_F703_unbound_counter(self):
        self.assert_diagnostic("REJECT_UNBOUND_COUNTER", authenticated_binding=False)

    def test_F703_unproven_provenance(self):
        self.assert_diagnostic("REJECT_UNKNOWN_PROVENANCE", counter_provenance=False)

    def test_F704_only_synthetic_eligible(self):
        self.assert_diagnostic("MODEL_ELIGIBLE")

    def test_F705_server_offline(self):
        self.assert_diagnostic("REJECT_OFFLINE_DEPENDENCY", source="server_receipt", online=False)

    def test_F705_server_online_still_model(self):
        self.assert_diagnostic("MODEL_ELIGIBLE", source="server_receipt", online=True)

    def test_F706_unknown_budget(self):
        self.assert_diagnostic("REJECT_WEAR_BUDGET", budget_known=False)

    def test_F706_empty_budget(self):
        self.assert_diagnostic("REJECT_WEAR_BUDGET", remaining_increments=0)

    def test_F706_missing_budget(self):
        self.assert_diagnostic("REJECT_WEAR_BUDGET", remaining_increments=None)

    def test_F707_counter_jump(self):
        self.assert_diagnostic("REJECT_COUNTER_DIVERGENCE", floor_generation=7)

    def test_F707_snapshot_rolled_back(self):
        self.assert_diagnostic("REJECT_COUNTER_DIVERGENCE", snapshot_generation=4)

    def test_F708_wrong_type_boolean_counter(self):
        self.assert_diagnostic("INVALID_INPUT", floor_generation=True)

    def test_F708_negative_counter(self):
        self.assert_diagnostic("INVALID_INPUT", floor_generation=-1)

    def test_F708_counter_overflow(self):
        self.assert_diagnostic("INVALID_INPUT", floor_generation=(1 << 64))

    def test_F708_spurious_field(self):
        result = m.assess_synthetic({**scenario(), "hardware_verified": True})
        self.assertEqual(result["diagnostic"], "INVALID_INPUT")

    def test_F708_release_requested(self):
        self.assert_diagnostic("INVALID_INPUT", release_requested=True)

    def test_F708_unknown_source(self):
        self.assert_diagnostic("INVALID_INPUT", source="unknown")

    def test_F709_candidate_valid(self):
        self.assertIsNone(m.validate_template(self.template))
        self.assertIsNone(m.load_and_validate())

    def test_F709_hardware_choice_not_allowed(self):
        value = copy.deepcopy(self.template)
        value["selected"] = "external_secure_element"
        with self.assertRaises(m.FloorError):
            m.validate_template(value)

    def test_F709_unknown_hardware_part_not_allowed(self):
        value = copy.deepcopy(self.template)
        value["external_device_part_number"] = "some-chip"
        with self.assertRaises(m.FloorError):
            m.validate_template(value)

    def test_F709_fake_unverified_claim(self):
        value = copy.deepcopy(self.template)
        value["counter_protocol"] = "VERIFIED"
        with self.assertRaises(m.FloorError):
            m.validate_template(value)

    def test_F709_duplicate_json_key(self):
        with self.assertRaises(m.tgcm6.TemplateError):
            json.loads('{"selected":null,"selected":"false"}',
                       object_pairs_hook=m.tgcm6.no_duplicate_keys)

    def test_F709_linked_tgcm6_failure(self):
        with patch.object(m.tgcm6, "load_and_validate", side_effect=m.tgcm6.TemplateError("bad")):
            with self.assertRaises(m.FloorError):
                m.load_and_validate()

    def test_F710_release_required_exit3(self):
        out = io.StringIO()
        with redirect_stdout(out):
            rc = m.main(["--require-release", "--json"])
        self.assertEqual(rc, 3)
        self.assertEqual(json.loads(out.getvalue())["production"], "BLOCKED")

    def test_valid_cli_still_blocked(self):
        out = io.StringIO()
        with redirect_stdout(out):
            rc = m.main(["--json"])
        self.assertEqual(rc, 0)
        self.assertEqual(json.loads(out.getvalue())["production"], "BLOCKED")


if __name__ == "__main__":
    unittest.main(verbosity=2)
