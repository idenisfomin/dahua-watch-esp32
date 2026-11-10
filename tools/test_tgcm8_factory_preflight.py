#!/usr/bin/env python3
"""TGCM8 factory preflight oracle: model-only, no device artifacts."""
from __future__ import annotations

import copy
import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tgcm8_factory_preflight as m


def claims(**changes):
    flags = {
        "inventory_confirmed": False,
        "key_custody_confirmed": False,
        "recovery_confirmed": False,
        "image_review_confirmed": False,
        "dual_review_confirmed": False,
    }
    flags.update(changes)
    return flags


def prefix_phases(n):
    return list(m.PHASES[:n])


class FactoryPreflightTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = json.loads(m.TEMPLATE.read_text(encoding="utf-8"))

    def check(self, phase_records, flags, expected):
        result = m.evaluate_mock_steps(phase_records, flags)
        self.assertEqual(result["diagnostic"], expected)
        self.assertEqual(result["release"], "BLOCKED")
        self.assertEqual(result["physical_action"], "NONE")
        self.assertEqual(result["evidence"], "SYNTHETIC_ONLY")

    def test_F801_valid_empty_template(self):
        self.assertIsNone(m.validate_template(self.base))
        self.assertIsNone(m.load_and_validate())

    def test_F802_records_disallowed(self):
        t = copy.deepcopy(self.base)
        t["phase_records"] = ["INVENTORY"]
        with self.assertRaises(m.PreflightError):
            m.validate_template(t)

    def test_F802_untrusted_block_assignment_field(self):
        t = copy.deepcopy(self.base)
        t["block_index"] = 1
        with self.assertRaises(m.PreflightError):
            m.validate_template(t)

    def test_F802_secret_claim_field(self):
        t = copy.deepcopy(self.base)
        t["signing_key"] = "fake"
        with self.assertRaises(m.PreflightError):
            m.validate_template(t)

    def test_F803_device_id_field(self):
        t = copy.deepcopy(self.base)
        t["device_id"] = "fake"
        with self.assertRaises(m.PreflightError):
            m.validate_template(t)

    def test_F803_signature_field(self):
        t = copy.deepcopy(self.base)
        t["signature"] = "fake"
        with self.assertRaises(m.PreflightError):
            m.validate_template(t)

    def test_F804_release_denied(self):
        t = copy.deepcopy(self.base)
        t["release"] = "ALLOWED"
        with self.assertRaises(m.PreflightError):
            m.validate_template(t)

    def test_F805_missing_inventory(self):
        self.check([], claims(), "HALT_NO_INVENTORY")

    def test_F806_inventory_and_custody_no_recovery(self):
        self.check(prefix_phases(2),
                   claims(inventory_confirmed=True, key_custody_confirmed=True),
                   "HALT_NO_RECOVERY")

    def test_F807_all_mock_flags_never_authorize(self):
        self.check(prefix_phases(5),
                   claims(inventory_confirmed=True, key_custody_confirmed=True,
                          recovery_confirmed=True, image_review_confirmed=True,
                          dual_review_confirmed=True),
                   "MODEL_READY_TO_REVIEW")

    def test_F808_wrong_order(self):
        self.check(["KEY_CUSTODY","INVENTORY"], claims(), "HALT_OUT_OF_ORDER")

    def test_F808_skip_recovery(self):
        self.check(["INVENTORY","KEY_CUSTODY","PARTITION_IMAGE_REVIEW"],
                   claims(inventory_confirmed=True, key_custody_confirmed=True),
                   "HALT_OUT_OF_ORDER")

    def test_F808_claim_phase_without_record(self):
        self.check(prefix_phases(1),
                   claims(inventory_confirmed=True, recovery_confirmed=True),
                   "HALT_OUT_OF_ORDER")

    def test_F808_recovery_phase_but_not_claimed(self):
        self.check(prefix_phases(3),
                   claims(inventory_confirmed=True, key_custody_confirmed=True),
                   "HALT_NO_RECOVERY")

    def test_F809_type_error(self):
        self.check(["INVENTORY"], {**claims(), "recovery_confirmed": "yes"}, "INVALID_INPUT")

    def test_F809_unknown_claim(self):
        self.check([], {**claims(), "signed_hardware": True}, "INVALID_INPUT")

    def test_F809_invalid_step(self):
        self.check(["INVENTORY", 123], claims(), "INVALID_INPUT")

    def test_F809_unknown_step(self):
        self.check(["INVENTORY", "DANGEROUS_STEP"], claims(), "HALT_OUT_OF_ORDER")

    def test_F809_too_many_steps(self):
        self.check(prefix_phases(5) + ["SIXTH"], claims(), "INVALID_INPUT")

    def test_F809_duplicate_json_key(self):
        with self.assertRaises(m.tgcm6.TemplateError):
            json.loads('{"release":"BLOCKED","release":"ALLOWED"}',
                       object_pairs_hook=m.tgcm6.no_duplicate_keys)

    def test_F809_symlink(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "target"
            p.write_text("synthetic", encoding="utf-8")
            symlink = Path(d) / "link"
            symlink.symlink_to(p)
            with patch.object(m, "TEMPLATE", symlink):
                with self.assertRaises(m.tgcm6.TemplateError):
                    m.load_and_validate()

    def test_F810_linked_gate_error(self):
        with patch.object(m.tgcm7, "load_and_validate", side_effect=m.tgcm7.FloorError("bad")):
            with self.assertRaises(m.PreflightError):
                m.load_and_validate()

    def test_F811_release_cli(self):
        stream = io.StringIO()
        with redirect_stdout(stream):
            rc = m.main(["--require-release", "--json"])
        self.assertEqual(rc, 3)
        self.assertEqual(json.loads(stream.getvalue())["release"], "BLOCKED")

    def test_cli_default_valid_but_release_denied(self):
        stream = io.StringIO()
        with redirect_stdout(stream):
            rc = m.main(["--json"])
        self.assertEqual(rc, 0)
        self.assertEqual(json.loads(stream.getvalue())["release"], "BLOCKED")


if __name__ == "__main__":
    unittest.main(verbosity=2)
