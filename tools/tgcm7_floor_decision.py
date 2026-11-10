#!/usr/bin/env python3
"""TGCM7: purely synthetic floor source comparison; never authorizes production."""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import tgcm6_factory_floor_model as tgcm6

ROOT = Path(__file__).resolve().parents[1]
CANDIDATES = ROOT / "profiles/tgcm7/floor-candidates.json"
OPTIONS = ["flash_local", "firmware_efuse", "external_secure_element", "server_receipt"]
TEMPLATE_KEYS = frozenset({
    "schema_version", "intent", "target", "sdk_commit", "options", "selected",
    "external_device_part_number", "counter_protocol", "host_binding",
    "source_evidence", "network_requirement", "firmware_security",
    "operations_allowed", "release_requested",
})
SCENARIO_KEYS = frozenset({
    "source", "counter_provenance", "authenticated_binding",
    "online", "budget_known", "remaining_increments", "snapshot_generation",
    "floor_generation", "release_requested",
})
MAX_GENERATION = (1 << 64) - 1


class FloorError(ValueError):
    """Rejected static template."""


def exact(v: object, expected: object, name: str) -> None:
    if type(v) is not type(expected) or v != expected:
        raise FloorError(name + ": unexpected value")


def validate_template(value: object) -> None:
    if not isinstance(value, dict) or set(value) != TEMPLATE_KEYS:
        raise FloorError("candidate: fields missing or unexpected")
    expected = {
        "schema_version": 1, "intent": "EVALUATION_ONLY", "target": "esp32s3",
        "sdk_commit": tgcm6.SDK_SHA, "options": OPTIONS, "selected": None,
        "external_device_part_number": None, "counter_protocol": "NOT_VERIFIED",
        "host_binding": "NOT_VERIFIED", "source_evidence": "NOT_VERIFIED",
        "network_requirement": "OFFLINE_CAPABLE_REQUIRED",
        "firmware_security": "NOT_ENABLED", "operations_allowed": False,
        "release_requested": False,
    }
    for name, reference in expected.items():
        exact(value[name], reference, name)


def load_and_validate() -> None:
    raw = tgcm6.read_fixed_regular_file(CANDIDATES)
    try:
        template = json.loads(raw, object_pairs_hook=tgcm6.no_duplicate_keys)
    except (json.JSONDecodeError, tgcm6.TemplateError) as exc:
        raise FloorError("candidate: malformed or duplicate JSON") from exc
    validate_template(template)
    try:
        tgcm6.load_and_validate()
    except tgcm6.TemplateError as exc:
        raise FloorError("linked TGCM6 invalid") from exc


def _result(diagnostic: str) -> dict[str, str]:
    return {"diagnostic": diagnostic, "device": "NOT_VERIFIED",
            "production": "BLOCKED", "network": "DISABLED", "admission": "NEVER"}


def _generation(v: object) -> bool:
    return type(v) is int and 1 <= v <= MAX_GENERATION


def assess_synthetic(scenario: object) -> dict[str, str]:
    """Compare synthetic claims; even MODEL_ELIGIBLE does not prove a counter."""
    if not isinstance(scenario, dict) or set(scenario) != SCENARIO_KEYS:
        return _result("INVALID_INPUT")
    source = scenario["source"]
    if type(source) is not str or source not in OPTIONS:
        return _result("INVALID_INPUT")
    if any(type(scenario[k]) is not bool for k in
           ("counter_provenance", "authenticated_binding", "online",
            "budget_known", "release_requested")):
        return _result("INVALID_INPUT")
    if scenario["release_requested"]:
        return _result("INVALID_INPUT")
    for k in ("snapshot_generation", "floor_generation"):
        if not _generation(scenario[k]):
            return _result("INVALID_INPUT")
    remaining = scenario["remaining_increments"]
    if remaining is not None and (type(remaining) is not int or
                                  remaining < 0 or remaining > MAX_GENERATION):
        return _result("INVALID_INPUT")
    if source == "flash_local":
        return _result("REJECT_UNTRUSTED_SOURCE")
    if source == "firmware_efuse":
        return _result("REJECT_FIRMWARE_ONLY")
    if source == "server_receipt" and not scenario["online"]:
        return _result("REJECT_OFFLINE_DEPENDENCY")
    if not scenario["authenticated_binding"]:
        return _result("REJECT_UNBOUND_COUNTER")
    if not scenario["counter_provenance"]:
        return _result("REJECT_UNKNOWN_PROVENANCE")
    if not scenario["budget_known"] or remaining is None or remaining == 0:
        return _result("REJECT_WEAR_BUDGET")
    if scenario["floor_generation"] != scenario["snapshot_generation"]:
        return _result("REJECT_COUNTER_DIVERGENCE")
    return _result("MODEL_ELIGIBLE")


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description="TGCM7 offline floor study, never release")
    p.add_argument("--json", action="store_true")
    p.add_argument("--require-release", action="store_true")
    args = p.parse_args(argv)
    try:
        load_and_validate()
    except (FloorError, tgcm6.TemplateError) as exc:
        report = {"candidate": "INVALID", "production": "BLOCKED",
                  "reason": str(exc)}
        status = 2
    else:
        report = {"candidate": "VALID", "production": "BLOCKED",
                  "reason": "no real independent authenticated floor selected or verified"}
        status = 3 if args.require_release else 0
    if args.json:
        print(json.dumps(report, sort_keys=True))
    else:
        print("CANDIDATE_" + report["candidate"] + " / RELEASE_BLOCKED")
        print(report["reason"])
    return status


if __name__ == "__main__":
    sys.exit(main())
