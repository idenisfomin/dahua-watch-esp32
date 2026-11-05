#!/usr/bin/env python3
"""TGCM6: offline factory-template linter and synthetic rollback comparison only.

No hardware access, signing, cryptographic verification, or production admission.
Even a MODEL_MATCH is not a trusted/verified state.
"""
from __future__ import annotations

import argparse
import json
import os
import stat
import sys
from pathlib import Path

import tgcm5_validate_profile as tgcm5

ROOT = Path(__file__).resolve().parents[1]
TEMPLATE = ROOT / "profiles" / "tgcm6" / "factory-template.json"

ROOT_KEYS = frozenset({
    "schema_version", "intent", "target", "esp_idf_tag", "sdk_commit",
    "linked_profile", "device_binding", "factory_approval", "physical_inventory",
    "signing_key_custody", "recovery_path", "independent_data_floor",
    "planned_hardware_operations", "hardware_operations_allowed",
    "release_requested", "key_roles",
})
ROLE_KEYS = frozenset({
    "role", "purpose", "block_key", "observed_state",
    "read_protected_required", "write_protected_required",
    "purpose_write_protected_required",
})
SDK_SHA = "880a203ae603d08a94d06aa01e0d6761958e5e9e"
EXPECTED_ROLES = (
    ("FLASH_XTS128", "XTS_AES_128_KEY", True),
    ("NVS_HMAC", "HMAC_UP", True),
    ("ENROLLMENT_HMAC", "HMAC_UP", True),
    ("SB_DIGEST0", "SECURE_BOOT_DIGEST0", False),
    ("SB_DIGEST1", "SECURE_BOOT_DIGEST1", False),
    ("SB_DIGEST2", "SECURE_BOOT_DIGEST2", False),
)
MAX_MODEL_GENERATION = (1 << 64) - 1


class TemplateError(ValueError):
    """A structurally untrusted or non-template factory manifest."""


def exact_keys(value: object, keys: frozenset[str], label: str) -> dict:
    if not isinstance(value, dict) or set(value) != keys:
        raise TemplateError(label + ": required/unknown fields mismatch")
    return value


def exact(value: object, expected: object, label: str) -> None:
    if type(value) is not type(expected) or value != expected:
        raise TemplateError(label + ": unexpected or forbidden value")


def no_duplicate_keys(items: list[tuple[str, object]]) -> dict:
    result = {}
    for key, value in items:
        if key in result:
            raise TemplateError("manifest: duplicate JSON key")
        result[key] = value
    return result


def read_fixed_regular_file(path: Path, max_bytes: int = 16384) -> str:
    """Read a fixed local file, rejecting final-component symlinks and large files.

    The project root is assumed trusted. Not a security boundary against
    someone already able to rewrite the parent directory or interpreter.
    """
    flags = os.O_RDONLY
    if hasattr(os, "O_CLOEXEC"):
        flags |= os.O_CLOEXEC
    if hasattr(os, "O_NOFOLLOW"):
        flags |= os.O_NOFOLLOW
    try:
        fd = os.open(path, flags)
        try:
            info = os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or info.st_size > max_bytes:
                raise TemplateError("manifest: nonregular or oversized input")
            # Read bounded bytes, regardless of a concurrent size change.
            data = os.read(fd, max_bytes + 1)
            if len(data) > max_bytes:
                raise TemplateError("manifest: file grew beyond limit")
            return data.decode("utf-8")
        finally:
            os.close(fd)
    except (OSError, UnicodeError) as exc:
        raise TemplateError("manifest: unreadable or untrusted input") from exc


def validate_template(manifest: object) -> None:
    """Static template-only rules. No proof or production gate exists."""
    m = exact_keys(manifest, ROOT_KEYS, "manifest")
    exact(m["schema_version"], 1, "schema_version")
    exact(m["intent"], "TEMPLATE_ONLY", "intent")
    exact(m["target"], "esp32s3", "target")
    exact(m["esp_idf_tag"], "v5.5.6", "esp_idf_tag")
    exact(m["sdk_commit"], SDK_SHA, "sdk_commit")
    exact(m["linked_profile"], "profiles/tgcm5/production-intent.json", "linked_profile")
    exact(m["device_binding"], None, "device_binding")
    exact(m["factory_approval"], "NOT_GRANTED", "factory_approval")
    exact(m["physical_inventory"], "NOT_OBTAINED", "physical_inventory")
    exact(m["signing_key_custody"], "NOT_VERIFIED", "signing_key_custody")
    exact(m["recovery_path"], "NOT_TESTED", "recovery_path")
    exact(m["independent_data_floor"], "UNSELECTED", "independent_data_floor")
    exact(m["planned_hardware_operations"], [], "planned_hardware_operations")
    exact(m["hardware_operations_allowed"], False, "hardware_operations_allowed")
    exact(m["release_requested"], False, "release_requested")

    roles = m["key_roles"]
    if not isinstance(roles, list) or len(roles) != len(EXPECTED_ROLES):
        raise TemplateError("key_roles: six independent symbolic roles required")
    for index, (role_name, purpose_name, needs_read_lock) in enumerate(EXPECTED_ROLES):
        record = exact_keys(roles[index], ROLE_KEYS, "key_role")
        exact(record["role"], role_name, "role")
        exact(record["purpose"], purpose_name, "purpose")
        exact(record["block_key"], None, "block_key")
        exact(record["observed_state"], "UNKNOWN", "observed_state")
        exact(record["read_protected_required"], needs_read_lock, "read_protected_required")
        exact(record["write_protected_required"], True, "write_protected_required")
        exact(record["purpose_write_protected_required"], True,
              "purpose_write_protected_required")
    # This fixed template never authorizes provisioning or proves free eFuse slots.


def load_and_validate() -> None:
    """Only known local files; does not resolve manifest-provided paths."""
    raw = read_fixed_regular_file(TEMPLATE)
    try:
        manifest = json.loads(raw, object_pairs_hook=no_duplicate_keys)
    except json.JSONDecodeError as exc:
        raise TemplateError("manifest: malformed JSON") from exc
    validate_template(manifest)
    try:
        tgcm5.inspect_files()
    except (tgcm5.ProfileError, OSError, ValueError) as exc:
        raise TemplateError("linked TGCM5 production intent invalid") from exc


def _model_result(diagnostic: str) -> dict[str, str]:
    return {
        "diagnostic": diagnostic,
        "policy": "STOPPED",
        "network_owner": "DISABLED",
        "release": "BLOCKED",
        "evidence": "SYNTHETIC_ONLY",
    }


def _valid_generation(value: object) -> bool:
    return type(value) is int and 1 <= value <= MAX_MODEL_GENERATION


def evaluate_recovery(snapshot_generation: object, floor_generation: object,
                      record_authenticated: object, floor_source: object) -> dict[str, str]:
    """Synthetic counter comparison; NEVER validates provenance, keys or durability.

    'mock_external' is a test double, not hardware attestation. Under a replay
    of both the state and the source of floor, equal counters can look valid.
    """
    if snapshot_generation is not None and not _valid_generation(snapshot_generation):
        return _model_result("INVALID_INPUT_MODEL")
    if floor_generation is not None and not _valid_generation(floor_generation):
        return _model_result("INVALID_INPUT_MODEL")
    if record_authenticated is not None and type(record_authenticated) is not bool:
        return _model_result("INVALID_INPUT_MODEL")
    if floor_source is not None and type(floor_source) is not str:
        return _model_result("INVALID_INPUT_MODEL")
    if snapshot_generation is None:
        return _model_result("NO_SNAPSHOT_MODEL")
    if floor_generation is None:
        return _model_result("NO_FLOOR_MODEL")
    if floor_source != "mock_external":
        return _model_result("NO_INDEPENDENT_FLOOR_MODEL")
    if record_authenticated is None:
        return _model_result("NO_AUTH_MODEL")
    if not record_authenticated:
        return _model_result("AUTH_FAILURE_MODEL")
    if snapshot_generation < floor_generation:
        return _model_result("ROLLBACK_DETECTED_MODEL")
    if snapshot_generation > floor_generation:
        return _model_result("UNANCHORED_FUTURE_MODEL")
    return _model_result("MODEL_MATCH")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="TGCM6 offline template; release always BLOCKED")
    parser.add_argument("--json", action="store_true", help="emit blocked status")
    parser.add_argument("--require-release", action="store_true",
                        help="fail deliberately: real release not supported")
    args = parser.parse_args(argv)
    try:
        load_and_validate()
    except TemplateError as exc:
        report = {
            "template": "INVALID", "release": "BLOCKED",
            "reason": str(exc),
        }
        code = 2
    else:
        report = {
            "template": "VALID", "release": "BLOCKED",
            "reason": "only symbolic factory intent; hardware and independent data floor unverified",
        }
        code = 3 if args.require_release else 0
    if args.json:
        print(json.dumps(report, sort_keys=True))
    else:
        print("TEMPLATE_" + report["template"] + " / RELEASE_" + report["release"])
        print(report["reason"])
    return code


if __name__ == "__main__":
    sys.exit(main())
