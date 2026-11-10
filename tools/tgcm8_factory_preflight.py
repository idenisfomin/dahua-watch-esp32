#!/usr/bin/env python3
"""TGCM8 offline factory review model.

A syntactic checklist and mock phase-order study. Never an authorization.
No device interface or command generation.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import tgcm6_factory_floor_model as tgcm6
import tgcm7_floor_decision as tgcm7

ROOT = Path(__file__).resolve().parents[1]
TEMPLATE = ROOT / "profiles/tgcm8/factory-preflight.json"
PHASES = (
    "INVENTORY", "KEY_CUSTODY", "RECOVERY_READY",
    "PARTITION_IMAGE_REVIEW", "TWO_PERSON_APPROVAL",
)
TEMPLATE_KEYS = frozenset({"schema_version", "intent", "phase_records", "release"})
CLAIM_KEYS = frozenset({
    "inventory_confirmed", "key_custody_confirmed",
    "recovery_confirmed", "image_review_confirmed",
    "dual_review_confirmed",
})


class PreflightError(ValueError):
    pass


def validate_template(value: object) -> None:
    if not isinstance(value, dict) or set(value) != TEMPLATE_KEYS:
        raise PreflightError("template: invalid fields")
    expected = {
        "schema_version": 1,
        "intent": "OFFLINE_REVIEW",
        "phase_records": [],
        "release": "BLOCKED",
    }
    for name, expected_value in expected.items():
        if type(value[name]) is not type(expected_value) or value[name] != expected_value:
            raise PreflightError("template: " + name + " is not an offline placeholder")


def load_and_validate() -> None:
    raw = tgcm6.read_fixed_regular_file(TEMPLATE)
    try:
        manifest = json.loads(raw, object_pairs_hook=tgcm6.no_duplicate_keys)
    except (json.JSONDecodeError, tgcm6.TemplateError) as exc:
        raise PreflightError("template: invalid JSON") from exc
    validate_template(manifest)
    try:
        tgcm7.load_and_validate()
    except (tgcm7.FloorError, tgcm6.TemplateError) as exc:
        raise PreflightError("linked TGCM7/TGCM6 invalid") from exc


def _answer(diagnostic: str) -> dict[str, str]:
    return {
        "diagnostic": diagnostic,
        "release": "BLOCKED",
        "physical_action": "NONE",
        "evidence": "SYNTHETIC_ONLY",
    }


def evaluate_mock_steps(phase_records: object, claims: object) -> dict[str, str]:
    """A list of mock phase labels is NOT proof that a factory step occurred."""
    if not isinstance(phase_records, list) or len(phase_records) > len(PHASES):
        return _answer("INVALID_INPUT")
    if any(type(p) is not str for p in phase_records):
        return _answer("INVALID_INPUT")
    if not isinstance(claims, dict) or set(claims) != CLAIM_KEYS:
        return _answer("INVALID_INPUT")
    if any(type(value) is not bool for value in claims.values()):
        return _answer("INVALID_INPUT")
    if phase_records != list(PHASES[:len(phase_records)]):
        return _answer("HALT_OUT_OF_ORDER")
    flags = (
        claims["inventory_confirmed"], claims["key_custody_confirmed"],
        claims["recovery_confirmed"], claims["image_review_confirmed"],
        claims["dual_review_confirmed"],
    )
    if any(flags[i] for i in range(len(phase_records), len(PHASES))):
        return _answer("HALT_OUT_OF_ORDER")
    if not flags[0]:
        return _answer("HALT_NO_INVENTORY")
    if not flags[1]:
        return _answer("HALT_INCOMPLETE_EVIDENCE")
    if not flags[2]:
        return _answer("HALT_NO_RECOVERY")
    if any(not flags[i] for i in range(len(phase_records))):
        return _answer("HALT_INCOMPLETE_EVIDENCE")
    if len(phase_records) != len(PHASES):
        return _answer("HALT_INCOMPLETE_EVIDENCE")
    return _answer("MODEL_READY_TO_REVIEW")


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description="TGCM8 offline factory mock; release blocked")
    p.add_argument("--json", action="store_true")
    p.add_argument("--require-release", action="store_true")
    a = p.parse_args(argv)
    try:
        load_and_validate()
    except (PreflightError, tgcm6.TemplateError) as exc:
        report = {"template": "INVALID", "release": "BLOCKED", "reason": str(exc)}
        code = 2
    else:
        report = {"template": "VALID", "release": "BLOCKED",
                  "reason": "no per-device evidence, keys, hardware inventory or recovery proof"}
        code = 3 if a.require_release else 0
    if a.json:
        print(json.dumps(report, sort_keys=True))
    else:
        print("TEMPLATE_" + report["template"] + " / RELEASE_" + report["release"])
    return code


if __name__ == "__main__":
    sys.exit(main())
