#!/usr/bin/env python3
"""TGCM5: strictly offline candidate-layout linter; never grants production admission.

No ESP-IDF, eFuse, serial, network, subprocess or device dependencies.
"""
from __future__ import annotations

import argparse
import csv
import io
import json
import re
import sys
from pathlib import Path

PROFILE_DIR = Path(__file__).resolve().parents[1] / "profiles" / "tgcm5"
PROFILE_FILE = PROFILE_DIR / "production-intent.json"
CSV_NAME = "partitions.candidate.csv"
FLASH_16M = 16 * 1024 * 1024

ROOT_KEYS = frozenset({
    "schema_version", "status", "target", "esp_idf_tag", "flash_bytes",
    "partition_table_offset", "partition_csv", "release_requested",
    "device_operations_allowed", "key_plan", "release_proofs",
})
KEY_PLAN_KEYS = frozenset({
    "efuse_blocks", "xts_bits", "nvs_hmac_up", "enrollment_hmac_up",
    "secure_boot_digest_slots", "block_assignment", "inventory_proven_unused",
})
RELEASE_PROOF_KEYS = frozenset({
    "hardware_security_verified", "protected_owner_state_verified",
    "independent_rollback_floor_verified", "signed_ota_recovery_hil_verified",
    "fr01_transport_retirement_hil_verified", "physical_enrollment_verified",
    "safety_stop_drain_verified", "dahua_network_policy_verified",
})
EXPECTED = {
    "nvs": ("data", "nvs"),
    "otadata": ("data", "ota"),
    "guard_sec": ("data", "nvs"),
    "phy_init": ("data", "phy"),
    "ota_0": ("app", "ota_0"),
    "ota_1": ("app", "ota_1"),
}
UINT = re.compile(r"(?:0[xX][0-9a-fA-F]+|[0-9]+)\Z")


class ProfileError(ValueError):
    """A rejected structure or untrusted release admission claim."""


def exact_keys(value: object, expected: frozenset[str], label: str) -> dict:
    if not isinstance(value, dict) or set(value) != expected:
        raise ProfileError(label + ": missing or unknown fields")
    return value


def exact(value: object, expected: object, label: str) -> None:
    if type(value) is not type(expected) or value != expected:
        raise ProfileError(label + ": rejected value")


def integer(value: object, expected: int, label: str) -> None:
    if type(value) is not int or value != expected:
        raise ProfileError(label + ": unexpected integer")


def uint(raw: str, label: str) -> int:
    if not UINT.fullmatch(raw):
        raise ProfileError(label + ": noncanonical numeric field")
    num = int(raw, 0) if raw.lower().startswith("0x") else int(raw, 10)
    if num < 0 or num > FLASH_16M:
        raise ProfileError(label + ": numeric range")
    return num


def validate(profile: object, partition_csv: str) -> None:
    """Validate only syntax and invariants, not hardware security or release readiness."""
    p = exact_keys(profile, ROOT_KEYS, "profile")
    integer(p["schema_version"], 1, "schema_version")
    exact(p["status"], "CANDIDATE_ONLY", "status")
    exact(p["target"], "esp32s3", "target")
    exact(p["esp_idf_tag"], "v5.5.6", "esp_idf_tag")
    integer(p["flash_bytes"], FLASH_16M, "flash_bytes")
    integer(p["partition_table_offset"], 0x10000, "partition_table_offset")
    exact(p["partition_csv"], CSV_NAME, "partition_csv")
    exact(p["release_requested"], False, "release_requested")
    exact(p["device_operations_allowed"], False, "device_operations_allowed")

    keys = exact_keys(p["key_plan"], KEY_PLAN_KEYS, "key_plan")
    integer(keys["efuse_blocks"], 6, "efuse_blocks")
    if type(keys["xts_bits"]) is not int or keys["xts_bits"] not in (128, 256):
        raise ProfileError("xts_bits: must be 128 or 256")
    integer(keys["nvs_hmac_up"], 1, "nvs_hmac_up")
    integer(keys["enrollment_hmac_up"], 1, "enrollment_hmac_up")
    slots = keys["secure_boot_digest_slots"]
    if (not isinstance(slots, list) or any(type(v) is not int for v in slots)
            or slots != [0, 1, 2]):
        raise ProfileError("secure_boot_digest_slots: rotation scheme not approved")
    required_blocks = (1 if keys["xts_bits"] == 128 else 2) + 2 + len(slots)
    if required_blocks > keys["efuse_blocks"]:
        raise ProfileError("key_plan: eFuse key block capacity exceeded")
    exact(keys["block_assignment"], None, "block_assignment")
    exact(keys["inventory_proven_unused"], False, "inventory_proven_unused")
    proofs = exact_keys(p["release_proofs"], RELEASE_PROOF_KEYS, "release_proofs")
    if any(type(v) is not bool or v is not False for v in proofs.values()):
        raise ProfileError("release_proofs: declarations cannot replace evidence")

    rows = []
    reader = csv.reader(io.StringIO(partition_csv, newline=""))
    for raw in reader:
        if not raw or not any(v.strip() for v in raw):
            continue
        if raw[0].lstrip().startswith("#"):
            continue
        if len(raw) != 6:
            raise ProfileError("partitions: expected six CSV columns")
        name, kind, subtype, raw_offset, raw_size, flags = (v.strip() for v in raw)
        if flags:
            raise ProfileError("partitions: no flash-encrypted/other flags approved")
        if not name or name not in EXPECTED:
            raise ProfileError("partitions: unknown/factory/test partition")
        if (kind, subtype) != EXPECTED[name]:
            raise ProfileError("partitions: type/subtype mismatch")
        offset = uint(raw_offset, "offset")
        size = uint(raw_size, "size")
        if not size:
            raise ProfileError("partitions: zero length")
        align = 0x10000 if kind == "app" else 0x1000
        if offset % align or size % align:
            raise ProfileError("partitions: alignment")
        if offset < p["partition_table_offset"] + 0x1000:
            raise ProfileError("partitions: overlap with partition table")
        if offset + size > p["flash_bytes"]:
            raise ProfileError("partitions: beyond flash boundary")
        rows.append((name, offset, size))
    if len(rows) != len(EXPECTED) or {x[0] for x in rows} != set(EXPECTED):
        raise ProfileError("partitions: missing/duplicate/extra entries")
    by_name = {name: (offset, size) for name, offset, size in rows}
    if by_name["otadata"][1] != 0x2000:
        raise ProfileError("otadata: expected exactly 0x2000 bytes")
    if by_name["nvs"][1] < 0x6000 or by_name["guard_sec"][1] < 0x6000:
        raise ProfileError("NVS partitions: insufficient declared capacity")
    if by_name["phy_init"][1] != 0x1000:
        raise ProfileError("phy_init: expected 0x1000 bytes")
    if by_name["ota_0"][1] != by_name["ota_1"][1]:
        raise ProfileError("OTA: slots must have equal size")
    if by_name["ota_0"][1] < 0x100000:
        raise ProfileError("OTA: candidate slots too small")
    if by_name["ota_0"][0] < 0x30000:
        raise ProfileError("OTA: insufficient candidate prefix budget")
    ordered = sorted(rows, key=lambda row: row[1])
    for left, right in zip(ordered, ordered[1:]):
        if left[1] + left[2] > right[1]:
            raise ProfileError("partitions: overlap")

    # Deliberately NO production PASS branch. Structural success is a blocked plan.


def no_symlink_read(path: Path, limit: int) -> str:
    if path.is_symlink() or not path.is_file():
        raise ProfileError("profile files: symlink/missing/nonregular file")
    if path.stat().st_size > limit:
        raise ProfileError("profile files: maximum size exceeded")
    try:
        return path.read_text(encoding="utf-8")
    except (OSError, UnicodeError) as exc:
        raise ProfileError("profile files: cannot read UTF-8") from exc


def no_duplicate_keys(pairs: list[tuple[str, object]]) -> dict:
    out = {}
    for key, value in pairs:
        if key in out:
            raise ProfileError("profile: duplicate JSON key")
        out[key] = value
    return out


def inspect_files() -> None:
    manifest = no_symlink_read(PROFILE_FILE, 16384)
    try:
        profile = json.loads(manifest, object_pairs_hook=no_duplicate_keys)
    except (json.JSONDecodeError, UnicodeError) as exc:
        raise ProfileError("profile: malformed JSON") from exc
    # Path choice is constant, and the manifest filename field is validated
    # before opening a potentially user-controlled CSV path.
    p = exact_keys(profile, ROOT_KEYS, "profile")
    exact(p["partition_csv"], CSV_NAME, "partition_csv")
    partition_text = no_symlink_read(PROFILE_DIR / CSV_NAME, 32768)
    validate(p, partition_text)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="TGCM5 offline structure check, release permanently BLOCKED")
    parser.add_argument("--json", action="store_true", help="emit machine-readable status")
    parser.add_argument("--require-release", action="store_true",
                        help="fail closed: this validator never authorizes production")
    args = parser.parse_args(argv)
    try:
        inspect_files()
    except ProfileError as exc:
        report = {"structure": "INVALID", "release": "BLOCKED", "reason": str(exc)}
        code = 2
    else:
        report = {"structure": "VALID", "release": "BLOCKED",
                  "reason": "offline layout only; independent hardware/security/HIL evidence missing"}
        code = 3 if args.require_release else 0
    if args.json:
        print(json.dumps(report, sort_keys=True))
    else:
        print("STRUCTURE_" + report["structure"] + " / RELEASE_" + report["release"])
        print(report["reason"])
    return code


if __name__ == "__main__":
    sys.exit(main())
