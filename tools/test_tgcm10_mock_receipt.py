#!/usr/bin/env python3
"""TGCM10 negative oracle; deterministic mock keys only, NO real credentials."""
from __future__ import annotations

import hashlib
import hmac
import sys
import unittest
from dataclasses import replace
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tgcm10_mock_receipt as m

DEVICE = "SYNTHETIC_DEVICE"
WITNESS = "SYNTHETIC_WITNESS"
STATE = b"synthetic owner/cursor/pause only"
CHALLENGE = hashlib.sha256(b"TGCM10 challenge A (synthetic)").digest()
CHALLENGE_B = hashlib.sha256(b"TGCM10 challenge B (synthetic)").digest()
KEY = hashlib.sha256(b"TGCM10 synthetic mock key: not a secret").digest()
OTHER_KEY = hashlib.sha256(b"TGCM10 other mock key: not a secret").digest()


def issue(**overrides):
    args = dict(device_id=DEVICE, witness_id=WITNESS, generation=7,
                floor_generation=7, snapshot=STATE, challenge=CHALLENGE,
                mock_key=KEY)
    args.update(overrides)
    return m.make_mock_receipt(**args)


def verify(receipt=None, **overrides):
    args = dict(snapshot=STATE, expected_device_id=DEVICE,
                expected_witness_id=WITNESS,
                expected_challenge=CHALLENGE, observed_mock_floor=7,
                mock_key=KEY)
    args.update(overrides)
    return m.verify_model(receipt if receipt is not None else issue(), **args)


class ReceiptModelTests(unittest.TestCase):
    def blocked(self, report, expected):
        self.assertEqual(report["diagnostic"], expected)
        self.assertEqual(report["policy"], "STOPPED")
        self.assertEqual(report["poll"], "NO_POLL")
        self.assertEqual(report["delete"], "NO_DELETE")
        self.assertEqual(report["ack"], "NO_ACK")
        self.assertEqual(report["release"], "BLOCKED")
        self.assertEqual(report["evidence"], "SYNTHETIC_ONLY")

    def test_C1001_valid_mock(self):
        self.blocked(verify(), "MODEL_MATCH")

    def test_C1001_determinism(self):
        self.assertEqual(issue(), issue())

    def test_C1002_modified_state(self):
        self.blocked(verify(snapshot=STATE+b"x"), "DIGEST_MISMATCH")

    def test_C1002_hash_field_tamper(self):
        corrupted = replace(issue(), state_digest=bytes(32))
        self.blocked(verify(corrupted), "DIGEST_MISMATCH")

    def test_C1003_generation_counter_diverge(self):
        self.blocked(verify(issue(generation=8)), "COUNTER_MISMATCH")

    def test_C1004_rollback_old(self):
        self.blocked(verify(issue(generation=6, floor_generation=6),
                            observed_mock_floor=7), "COUNTER_MISMATCH")

    def test_C1004_rollback_future(self):
        self.blocked(verify(issue(generation=8, floor_generation=8),
                            observed_mock_floor=7), "COUNTER_MISMATCH")

    def test_C1005_wrong_device(self):
        self.blocked(verify(expected_device_id="OTHER_DEVICE"), "CONTEXT_MISMATCH")

    def test_C1005_wrong_witness(self):
        self.blocked(verify(expected_witness_id="OTHER_WITNESS"), "CONTEXT_MISMATCH")

    def test_C1005_wrong_challenge(self):
        self.blocked(verify(expected_challenge=CHALLENGE_B), "CONTEXT_MISMATCH")

    def test_C1005_swapped_context_not_interchangeable(self):
        old = issue()
        swapped = replace(old, device_id=WITNESS, witness_id=DEVICE)
        self.blocked(verify(swapped, expected_device_id=WITNESS,
                            expected_witness_id=DEVICE), "MAC_MISMATCH")

    def test_C1006_modified_mac(self):
        original = issue()
        corrupted = replace(original, mac=bytes([original.mac[0] ^ 1]) + original.mac[1:])
        self.blocked(verify(corrupted), "MAC_MISMATCH")

    def test_C1006_wrong_key(self):
        self.blocked(verify(mock_key=OTHER_KEY), "MAC_MISMATCH")

    def test_C1006_changed_generation_and_floor_but_not_mac(self):
        changed = replace(issue(), generation=9, floor_generation=9)
        self.blocked(verify(changed, observed_mock_floor=9), "MAC_MISMATCH")

    def test_C1007_replay_old_challenge(self):
        self.blocked(verify(expected_challenge=CHALLENGE_B), "CONTEXT_MISMATCH")

    def test_C1008_replay_entire_old_tuple_is_model_match(self):
        old = issue(generation=3, floor_generation=3)
        self.blocked(verify(old, observed_mock_floor=3), "MODEL_MATCH")

    def test_C1009_floor_missing(self):
        self.blocked(verify(observed_mock_floor=None), "FLOOR_UNAVAILABLE_MODEL")

    def test_C1010_floor_mismatch(self):
        self.blocked(verify(observed_mock_floor=8), "COUNTER_MISMATCH")

    def test_C1011_wrong_receipt_type(self):
        self.blocked(verify(receipt={"not": "a receipt"}), "INVALID_INPUT")

    def test_C1011_empty_id_issuer(self):
        with self.assertRaises(ValueError):
            issue(device_id="")

    def test_C1011_unicode_id_issuer(self):
        with self.assertRaises(ValueError):
            issue(device_id="УСТРОЙСТВО")

    def test_C1011_id_too_long_issuer(self):
        with self.assertRaises(ValueError):
            issue(device_id="A" * 65)

    def test_C1011_bool_generation_issuer(self):
        with self.assertRaises(ValueError):
            issue(generation=True)

    def test_C1011_zero_generation_issuer(self):
        with self.assertRaises(ValueError):
            issue(generation=0)

    def test_C1011_uint64_overflow_issuer(self):
        with self.assertRaises(ValueError):
            issue(generation=(1 << 64))

    def test_C1011_wrong_snapshot_issuer(self):
        with self.assertRaises(ValueError):
            issue(snapshot="not bytes")

    def test_C1011_empty_snapshot_issuer(self):
        with self.assertRaises(ValueError):
            issue(snapshot=b"")

    def test_C1011_snapshot_oversized_issuer(self):
        with self.assertRaises(ValueError):
            issue(snapshot=b"x" * 4097)

    def test_C1011_wrong_nonce_size_issuer(self):
        with self.assertRaises(ValueError):
            issue(challenge=b"a" * 31)

    def test_C1011_invalid_key_size_issuer(self):
        with self.assertRaises(ValueError):
            issue(mock_key=b"x" * 31)

    def test_C1011_bool_floor_verifier(self):
        self.blocked(verify(observed_mock_floor=True), "INVALID_INPUT")

    def test_C1011_wrong_nonce_verifier(self):
        self.blocked(verify(expected_challenge="string"), "INVALID_INPUT")

    def test_C1011_wrong_digest_field_verifier(self):
        corrupted = replace(issue(), state_digest=b"digest")
        self.blocked(verify(corrupted), "INVALID_INPUT")

    def test_C1011_wrong_mac_field_verifier(self):
        corrupted = replace(issue(), mac=b"short")
        self.blocked(verify(corrupted), "INVALID_INPUT")

    def test_C1011_invalid_object_field_verifier(self):
        corrupted = replace(issue(), generation=None)
        self.blocked(verify(corrupted), "INVALID_INPUT")

    def test_C1011_invalid_expected_device(self):
        self.blocked(verify(expected_device_id="lowercase"), "INVALID_INPUT")

    def test_C1011_snapshot_too_large_verifier(self):
        self.blocked(verify(snapshot=b"x" * 4097), "INVALID_INPUT")

    def test_C1011_wrong_mock_key_type(self):
        self.blocked(verify(mock_key="not bytes"), "INVALID_INPUT")

    def test_C1011_int_floor_overflow_verifier(self):
        self.blocked(verify(observed_mock_floor=2**64), "INVALID_INPUT")

    def test_C1012_missing_fields(self):
        self.blocked(verify(receipt=object()), "INVALID_INPUT")

    def test_C1013_same_session_replay_remains_model_match(self):
        receipt = issue()
        self.blocked(verify(receipt), "MODEL_MATCH")
        self.blocked(verify(receipt), "MODEL_MATCH")

    def test_C1014_untrusted_issuer_can_issue_old_pair(self):
        self.blocked(verify(issue(generation=2, floor_generation=2),
                            observed_mock_floor=2), "MODEL_MATCH")

    def test_C1015_version_or_domain_mismatch(self):
        receipt = issue()
        with patch.object(m, "DOMAIN", b"other-protocol/version"):
            self.blocked(verify(receipt), "MAC_MISMATCH")

    def test_C1015_key_domain_rfc4231_library_vector(self):
        # RFC 4231 test case 1 checks the standard-library HMAC-SHA256 primitive.
        digest = hmac.new(bytes([0x0b]) * 20, b"Hi There", hashlib.sha256).hexdigest()
        self.assertEqual(digest,
            "b0344c61d8db38535ca8afceaf0bf12b"
            "881dc200c9833da726e9376c2e32cff7")

    def test_C1016_max_snapshot_and_uint64_valid(self):
        receipt = issue(generation=m.UINT64_MAX, floor_generation=m.UINT64_MAX,
                        snapshot=b"x" * 4096)
        self.blocked(verify(receipt, snapshot=b"x" * 4096,
                            observed_mock_floor=m.UINT64_MAX), "MODEL_MATCH")

    def test_C1016_zero_hardware_apis(self):
        # Source inspection in a test is a structural negative check, not a proof
        # of complete absence of side effects in arbitrary imported code.
        from pathlib import Path
        text = Path(m.__file__).read_text(encoding="utf-8")
        for token in ("import serial", "import requests", "import socket",
                      "subprocess", "esptool", "esp_efuse", "nvs_flash"):
            self.assertNotIn(token, text)

if __name__ == "__main__":
    unittest.main(verbosity=2)
