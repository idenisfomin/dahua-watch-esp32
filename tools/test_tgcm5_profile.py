#!/usr/bin/env python3
"""Host-only independent negative-oracle checks for TGCM5 structural linter."""
from __future__ import annotations

import copy
import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tgcm5_validate_profile as v


class Tgcm5Oracle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = json.loads(v.PROFILE_FILE.read_text(encoding="utf-8"))
        cls.csv_text = (v.PROFILE_DIR / v.CSV_NAME).read_text(encoding="utf-8")

    def altered(self, mutate=None, csv_text=None):
        profile = copy.deepcopy(self.base)
        if mutate is not None:
            mutate(profile)
        return profile, self.csv_text if csv_text is None else csv_text

    def reject(self, profile, csv_text):
        with self.assertRaises(v.ProfileError):
            v.validate(profile, csv_text)

    def test_V01_valid_structure_does_not_grant_release(self):
        profile, table = self.altered()
        self.assertIsNone(v.validate(profile, table))

    def test_V02_explicit_release_attempt(self):
        p, c = self.altered(lambda p: p.__setitem__("release_requested", True))
        self.reject(p, c)

    def test_V03_hardware_write_permission_attempt(self):
        p, c = self.altered(lambda p: p.__setitem__("device_operations_allowed", True))
        self.reject(p, c)

    def test_V04_xts256_exceeds_six_efuse_blocks(self):
        p, c = self.altered(lambda p: p["key_plan"].__setitem__("xts_bits", 256))
        with self.assertRaisesRegex(v.ProfileError, "capacity"):
            v.validate(p, c)

    def test_V05_missing_nvs_hmac_role(self):
        p, c = self.altered(lambda p: p["key_plan"].__setitem__("nvs_hmac_up", 0))
        self.reject(p, c)

    def test_V05_missing_enrollment_hmac_role(self):
        p, c = self.altered(lambda p: p["key_plan"].__setitem__("enrollment_hmac_up", 0))
        self.reject(p, c)

    def test_V05_imaginary_assigned_block(self):
        p, c = self.altered(lambda p: p["key_plan"].__setitem__("block_assignment", [0, 1, 2]))
        self.reject(p, c)

    def test_V06_partition_overlap(self):
        c = self.csv_text.replace("0x19000,0x8000", "0x18000,0x8000")
        self.reject(self.base, c)

    def test_V07_partition_past_flash_end(self):
        c = self.csv_text.replace("0x730000,0x700000", "0xF00000,0x700000")
        self.reject(self.base, c)

    def test_V07_table_overlap(self):
        c = self.csv_text.replace("0x11000,0x6000", "0x10000,0x6000")
        self.reject(self.base, c)

    def test_V08_ota_alignment(self):
        c = self.csv_text.replace("0x30000,0x700000", "0x31000,0x700000")
        self.reject(self.base, c)

    def test_V08_ota_unequal(self):
        c = self.csv_text.replace("0x730000,0x700000", "0x730000,0x600000")
        self.reject(self.base, c)

    def test_V09_missing_guard_sec(self):
        c = self.csv_text.replace("guard_sec,data,nvs,0x19000,0x8000,\n", "")
        self.reject(self.base, c)

    def test_V09_missing_otadata(self):
        c = self.csv_text.replace("otadata,data,ota,0x17000,0x2000,\n", "")
        self.reject(self.base, c)

    def test_V09_factory_image_rejected(self):
        c = self.csv_text.replace("ota_0,app,ota_0", "factory,app,factory")
        self.reject(self.base, c)

    def test_V10_otadata_wrong_size(self):
        c = self.csv_text.replace("0x17000,0x2000", "0x17000,0x1000")
        self.reject(self.base, c)

    def test_V10_guard_sec_wrong_type(self):
        c = self.csv_text.replace("guard_sec,data,nvs", "guard_sec,data,spiffs")
        self.reject(self.base, c)

    def test_V11_extra_manifest_field(self):
        p, c = self.altered(lambda p: p.__setitem__("unverified_key", "unsafe"))
        self.reject(p, c)

    def test_V11_invalid_schema_version_boolean(self):
        p, c = self.altered(lambda p: p.__setitem__("schema_version", True))
        self.reject(p, c)

    def test_V11_numeric_csv_rejected(self):
        c = self.csv_text.replace("0x19000", "0xG9000")
        self.reject(self.base, c)

    def test_V11_unverified_claim_as_true(self):
        p, c = self.altered(lambda p: p["release_proofs"].__setitem__(
            "independent_rollback_floor_verified", True))
        self.reject(p, c)

    def test_V12_missing_file(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(v.ProfileError):
                v.no_symlink_read(Path(d) / "missing.json", 100)

    def test_V15_release_cli_returns_blocked_code(self):
        stream = io.StringIO()
        with redirect_stdout(stream):
            rc = v.main(["--require-release", "--json"])
        self.assertEqual(rc, 3)
        output = json.loads(stream.getvalue())
        self.assertEqual(output["structure"], "VALID")
        self.assertEqual(output["release"], "BLOCKED")

    def test_V16_path_traversal(self):
        p, c = self.altered(lambda p: p.__setitem__("partition_csv", "../other.csv"))
        self.reject(p, c)

    def test_V16_symlink_is_not_followed(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            target = root / "outside.txt"
            target.write_text("synthetic", encoding="utf-8")
            link = root / "link.csv"
            link.symlink_to(target)
            with self.assertRaises(v.ProfileError):
                v.no_symlink_read(link, 1024)

    def test_V17_guard_sec_encrypted_flag_rejected(self):
        c = self.csv_text.replace("guard_sec,data,nvs,0x19000,0x8000,",
                                  "guard_sec,data,nvs,0x19000,0x8000,encrypted")
        self.reject(self.base, c)

    def test_V18_duplicate_label(self):
        c = self.csv_text.replace("ota_1,app,ota_1", "ota_0,app,ota_0")
        self.reject(self.base, c)

    def test_V18_unexpected_partition(self):
        c = self.csv_text + "factory,app,factory,0xE40000,0x100000,\n"
        self.reject(self.base, c)

    def test_V18_wrong_csv_column_count(self):
        c = self.csv_text.replace("0x19000,0x8000,", "0x19000,0x8000")
        self.reject(self.base, c)

    def test_duplicate_json_key_is_rejected(self):
        with self.assertRaises(v.ProfileError):
            json.loads('{"status": "first", "status": "second"}',
                       object_pairs_hook=v.no_duplicate_keys)

    def test_plain_valid_cli_never_prints_release_allowed(self):
        stream = io.StringIO()
        with redirect_stdout(stream):
            rc = v.main(["--json"])
        self.assertEqual(rc, 0)
        output = json.loads(stream.getvalue())
        self.assertEqual(output["structure"], "VALID")
        self.assertEqual(output["release"], "BLOCKED")


if __name__ == "__main__":
    unittest.main(verbosity=2)
