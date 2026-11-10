#!/usr/bin/env python3
"""TGCM6 oracle: no device, keys or network; synthetic counters only."""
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
import tgcm6_factory_floor_model as g


class FactoryManifestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.template = json.loads(g.TEMPLATE.read_text(encoding="utf-8"))

    def changed(self, change):
        result = copy.deepcopy(self.template)
        change(result)
        return result

    def reject(self, value):
        with self.assertRaises(g.TemplateError):
            g.validate_template(value)

    def test_F01_valid_symbolic_template(self):
        self.assertIsNone(g.validate_template(copy.deepcopy(self.template)))

    def test_F01_linked_tgcm5_validation(self):
        self.assertIsNone(g.load_and_validate())

    def test_F02_release_denied(self):
        self.reject(self.changed(lambda p: p.__setitem__("release_requested", True)))

    def test_F02_device_ops_denied(self):
        self.reject(self.changed(lambda p: p.__setitem__("hardware_operations_allowed", True)))

    def test_F02_planned_actions_denied(self):
        self.reject(self.changed(lambda p: p.__setitem__("planned_hardware_operations", ["burn"])))

    def test_F03_block_index_denied(self):
        self.reject(self.changed(lambda p: p["key_roles"][0].__setitem__("block_key", 0)))

    def test_F03_real_device_binding_denied(self):
        self.reject(self.changed(lambda p: p.__setitem__("device_binding", "synthetic-id")))

    def test_F03_added_digest_field_denied(self):
        self.reject(self.changed(lambda p: p["key_roles"][0].__setitem__("digest", "dummy")))

    def test_F04_claim_unused_denied(self):
        self.reject(self.changed(lambda p: p["key_roles"][0].__setitem__("observed_state", "EMPTY")))

    def test_F04_approval_claim_denied(self):
        self.reject(self.changed(lambda p: p.__setitem__("factory_approval", "GRANTED")))

    def test_F04_inventory_claim_denied(self):
        self.reject(self.changed(lambda p: p.__setitem__("physical_inventory", "VERIFIED")))

    def test_F05_duplicate_role_denied(self):
        self.reject(self.changed(lambda p: p["key_roles"][1].__setitem__("role", "FLASH_XTS128")))

    def test_F05_wrong_role_purpose_denied(self):
        self.reject(self.changed(lambda p: p["key_roles"][1].__setitem__("purpose", "XTS_AES_128_KEY")))

    def test_F05_wrong_number_of_roles(self):
        self.reject(self.changed(lambda p: p["key_roles"].pop()))

    def test_F05_unapproved_reordering(self):
        self.reject(self.changed(lambda p: p["key_roles"].reverse()))

    def test_F06_digest_read_locked(self):
        self.reject(self.changed(lambda p: p["key_roles"][3].__setitem__(
            "read_protected_required", True)))

    def test_F07_flash_not_read_locked(self):
        self.reject(self.changed(lambda p: p["key_roles"][0].__setitem__(
            "read_protected_required", False)))

    def test_F07_hmac_not_read_locked(self):
        self.reject(self.changed(lambda p: p["key_roles"][2].__setitem__(
            "read_protected_required", False)))

    def test_F08_write_lock_missing(self):
        self.reject(self.changed(lambda p: p["key_roles"][5].__setitem__(
            "write_protected_required", False)))

    def test_F08_purpose_lock_missing(self):
        self.reject(self.changed(lambda p: p["key_roles"][1].__setitem__(
            "purpose_write_protected_required", False)))

    def test_F09_invalid_schema(self):
        self.reject(self.changed(lambda p: p.__setitem__("schema_version", True)))

    def test_F09_extra_root_field(self):
        self.reject(self.changed(lambda p: p.__setitem__("allow_production", True)))

    def test_F09_duplicate_json_key(self):
        with self.assertRaises(g.TemplateError):
            json.loads('{"intent":"first","intent":"second"}',
                       object_pairs_hook=g.no_duplicate_keys)

    def test_F09_wrong_sdk_tag(self):
        self.reject(self.changed(lambda p: p.__setitem__("esp_idf_tag", "v6.1")))

    def test_F10_wrong_linked_profile(self):
        self.reject(self.changed(lambda p: p.__setitem__("linked_profile", "../secret")))

    def test_F10_tgcm5_corruption_is_error(self):
        with patch.object(g.tgcm5, "inspect_files", side_effect=g.tgcm5.ProfileError("bad")):
            with self.assertRaises(g.TemplateError):
                g.load_and_validate()

    def test_F11_explicit_release_does_not_pass(self):
        stream = io.StringIO()
        with redirect_stdout(stream):
            rc = g.main(["--require-release", "--json"])
        self.assertEqual(rc, 3)
        result = json.loads(stream.getvalue())
        self.assertEqual(result["template"], "VALID")
        self.assertEqual(result["release"], "BLOCKED")

    def test_F11_default_valid_cli_still_blocked(self):
        stream = io.StringIO()
        with redirect_stdout(stream):
            rc = g.main(["--json"])
        self.assertEqual(rc, 0)
        self.assertEqual(json.loads(stream.getvalue())["release"], "BLOCKED")

    def test_file_missing_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises(g.TemplateError):
                g.read_fixed_regular_file(Path(directory) / "absent.json")

    def test_file_symlink_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            f = Path(directory) / "target.json"
            f.write_text("synthetic", encoding="utf-8")
            link = Path(directory) / "link.json"
            link.symlink_to(f)
            with self.assertRaises(g.TemplateError):
                g.read_fixed_regular_file(link)

    def test_file_exceeds_limit_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            f = Path(directory) / "too-large.json"
            f.write_bytes(b"x" * 100)
            with self.assertRaises(g.TemplateError):
                g.read_fixed_regular_file(f, max_bytes=32)

    def test_malformed_json_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            f = Path(directory) / "bad.json"
            f.write_text("{bad", encoding="utf-8")
            with patch.object(g, "TEMPLATE", f):
                with self.assertRaises(g.TemplateError):
                    g.load_and_validate()


class RecoveryModelTests(unittest.TestCase):
    def evaluate(self, snapshot, floor, auth, source):
        answer = g.evaluate_recovery(snapshot, floor, auth, source)
        self.assertEqual(answer["policy"], "STOPPED")
        self.assertEqual(answer["network_owner"], "DISABLED")
        self.assertEqual(answer["release"], "BLOCKED")
        self.assertEqual(answer["evidence"], "SYNTHETIC_ONLY")
        return answer["diagnostic"]

    def test_R01_missing_all(self):
        self.assertEqual(self.evaluate(None, None, None, None), "NO_SNAPSHOT_MODEL")

    def test_R01_missing_floor(self):
        self.assertEqual(self.evaluate(5, None, None, None), "NO_FLOOR_MODEL")

    def test_R01_missing_auth(self):
        self.assertEqual(self.evaluate(5, 5, None, "mock_external"), "NO_AUTH_MODEL")

    def test_R02_floor_in_flash(self):
        self.assertEqual(self.evaluate(5, 5, True, "flash"), "NO_INDEPENDENT_FLOOR_MODEL")

    def test_R02_floor_in_nvs(self):
        self.assertEqual(self.evaluate(5, 5, True, "nvs"), "NO_INDEPENDENT_FLOOR_MODEL")

    def test_R02_firmware_version_is_not_data_floor(self):
        self.assertEqual(self.evaluate(5, 5, True, "efuse_secure_version"),
                         "NO_INDEPENDENT_FLOOR_MODEL")

    def test_R02_unrecognized_source_rejected(self):
        self.assertEqual(self.evaluate(5, 5, True, "claimed_attested"),
                         "NO_INDEPENDENT_FLOOR_MODEL")

    def test_R03_older_snapshot(self):
        self.assertEqual(self.evaluate(4, 5, True, "mock_external"),
                         "ROLLBACK_DETECTED_MODEL")

    def test_R04_newer_snapshot(self):
        self.assertEqual(self.evaluate(6, 5, True, "mock_external"),
                         "UNANCHORED_FUTURE_MODEL")

    def test_R05_equal_values_are_still_stopped(self):
        self.assertEqual(self.evaluate(5, 5, True, "mock_external"), "MODEL_MATCH")

    def test_R06_invalid_auth_tag(self):
        self.assertEqual(self.evaluate(5, 5, False, "mock_external"),
                         "AUTH_FAILURE_MODEL")

    def test_R07_boolean_counter_rejected(self):
        self.assertEqual(self.evaluate(True, 1, True, "mock_external"),
                         "INVALID_INPUT_MODEL")

    def test_R07_negative_generation(self):
        self.assertEqual(self.evaluate(-1, 5, True, "mock_external"),
                         "INVALID_INPUT_MODEL")

    def test_R07_counter_overflow(self):
        self.assertEqual(self.evaluate(g.MAX_MODEL_GENERATION + 1, 5, True, "mock_external"),
                         "INVALID_INPUT_MODEL")

    def test_R07_invalid_auth_input(self):
        self.assertEqual(self.evaluate(5, 5, "true", "mock_external"),
                         "INVALID_INPUT_MODEL")

    def test_R07_invalid_floor_input(self):
        self.assertEqual(self.evaluate(5, 5, True, True),
                         "INVALID_INPUT_MODEL")

    def test_R08_replaying_entire_pair_looks_matching_but_is_blocked(self):
        fresh = self.evaluate(9, 9, True, "mock_external")
        replay = self.evaluate(3, 3, True, "mock_external")
        self.assertEqual((fresh, replay), ("MODEL_MATCH", "MODEL_MATCH"))

    def test_R09_power_cut_pre_floor_advance(self):
        self.assertEqual(self.evaluate(6, 5, True, "mock_external"),
                         "UNANCHORED_FUTURE_MODEL")

    def test_R09_power_cut_post_floor_advance(self):
        self.assertEqual(self.evaluate(5, 6, True, "mock_external"),
                         "ROLLBACK_DETECTED_MODEL")

    def test_R10_external_claim_cannot_be_used_for_release(self):
        result = self.evaluate(5, 5, True, "mock_external")
        self.assertEqual(result, "MODEL_MATCH")

    def test_model_max_generation_equality(self):
        self.assertEqual(self.evaluate(g.MAX_MODEL_GENERATION,
                                       g.MAX_MODEL_GENERATION,
                                       True, "mock_external"), "MODEL_MATCH")


if __name__ == "__main__":
    unittest.main(verbosity=2)
