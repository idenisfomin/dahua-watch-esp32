#!/usr/bin/env python3
"""TGCM9 host-only crash/floor model. No ESP SDK, NVS or hardware access.

IMPORTANT: all 'authentication' fields are synthetic assumptions, NOT
cryptographic verification. No path allows polling, deletion or release.
"""
from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass, replace
from typing import Optional

MAX_GENERATION = (1 << 64) - 1
PHASES = ("STOP_DRAIN", "PREPARE", "DURABLE_READBACK",
          "FLOOR_ADVANCE", "FINALIZE", "REOPEN_COMPARE")


@dataclass(frozen=True)
class SyntheticState:
    committed_generation: int
    floor_generation: Optional[int]
    pending_generation: Optional[int] = None
    pending_durable: bool = False
    stop_durable: bool = True
    snapshot_authenticated: bool = True
    floor_authenticated: bool = True
    floor_jump_observed: bool = False


def _result(diagnostic: str, phase: int) -> dict[str, object]:
    return {"diagnostic": diagnostic, "cut_after": phase,
            "policy": "STOPPED", "poll": "NO_POLL", "delete": "NO_DELETE",
            "ack": "NO_ACK", "release": "BLOCKED", "evidence": "SYNTHETIC_ONLY"}


def _valid_int(value: object, lo: int, hi: int) -> bool:
    return type(value) is int and lo <= value <= hi


def recovery(state: object, phase: int = 0) -> dict[str, object]:
    """Independent synthetic readback oracle, including security fail-close."""
    if not _valid_int(phase, 0, len(PHASES)) or not isinstance(state, SyntheticState):
        return _result("INVALID_INPUT", -1)
    s = state
    if not _valid_int(s.committed_generation, 1, MAX_GENERATION):
        return _result("INVALID_INPUT", phase)
    if s.pending_generation is None and s.pending_durable:
        return _result("INVALID_INPUT", phase)
    for gen in (s.committed_generation, s.pending_generation, s.floor_generation):
        if gen is not None and not _valid_int(gen, 1, MAX_GENERATION):
            return _result("INVALID_INPUT", phase)
    if s.pending_generation is not None and s.pending_generation <= s.committed_generation:
        return _result("INVALID_INPUT", phase)
    if any(type(v) is not bool for v in (
            s.pending_durable, s.stop_durable, s.snapshot_authenticated,
            s.floor_authenticated, s.floor_jump_observed)):
        return _result("INVALID_INPUT", phase)
    if not s.stop_durable:
        return _result("STOP_NOT_DURABLE", phase)
    if not s.snapshot_authenticated:
        return _result("AUTH_FAILURE_MODEL", phase)
    if s.floor_generation is None:
        return _result("FLOOR_UNAVAILABLE_MODEL", phase)
    if not s.floor_authenticated:
        return _result("FLOOR_UNVERIFIED_MODEL", phase)
    if s.floor_jump_observed:
        return _result("FLOOR_DIVERGENCE_MODEL", phase)
    if s.committed_generation < s.floor_generation:
        return _result("ROLLBACK_DETECTED_MODEL", phase)
    if s.committed_generation > s.floor_generation:
        return _result("UNANCHORED_FUTURE_MODEL", phase)
    if s.pending_generation is not None:
        return _result("PENDING_UNRESOLVED_MODEL", phase)
    return _result("MODEL_MATCH", phase)


def simulate(initial: object = 5, cut_after: object = 6,
             counter_increment: object = 1, auth_ok: object = True,
             floor_available: object = True, floor_auth_ok: object = True,
             stopped_durable: object = True) -> dict[str, object]:
    """Run a deterministic mock transaction, interrupted after cut_after steps.

    A mock counter may increment >1 in a power-loss scenario, as described
    by Microchip for some ATECC608B variants. This is not a driver or HIL.
    """
    if (not _valid_int(initial, 1, MAX_GENERATION - 3) or
            not _valid_int(cut_after, 0, len(PHASES)) or
            not _valid_int(counter_increment, 1, 3) or
            any(type(v) is not bool for v in
                (auth_ok, floor_available, floor_auth_ok, stopped_durable))):
        return _result("INVALID_INPUT", -1)
    s = SyntheticState(
        committed_generation=initial,
        floor_generation=initial if floor_available else None,
        snapshot_authenticated=auth_ok,
        floor_authenticated=floor_auth_ok,
        stop_durable=stopped_durable,
    )
    if not s.stop_durable:
        return recovery(s, cut_after)
    next_gen = initial + 1
    for phase in range(1, cut_after + 1):
        if phase == 1:
            pass  # STOP_DRAIN: existing STOPPED latch is assumed.
        elif phase == 2:
            s = replace(s, pending_generation=next_gen)
        elif phase == 3:
            s = replace(s, pending_durable=True)
        elif phase == 4:
            if s.floor_generation is not None and s.floor_authenticated:
                s = replace(s, floor_generation=s.floor_generation + counter_increment,
                            floor_jump_observed=(counter_increment != 1))
        elif phase == 5:
            if (s.pending_durable and s.pending_generation == next_gen
                    and s.floor_generation == next_gen and s.floor_authenticated
                    and s.snapshot_authenticated and not s.floor_jump_observed):
                s = replace(s, committed_generation=next_gen,
                            pending_generation=None, pending_durable=False)
        elif phase == 6:
            pass  # REOPEN_COMPARE: never enables network.
    return recovery(s, cut_after)


def run_fault_matrix() -> dict[str, object]:
    outcomes: dict[str, int] = {}
    cases = 0
    violations = 0
    for cut in range(7):
        for increment in (1, 2, 3):
            for auth in (True, False):
                for floor in (True, False):
                    for stopped in (True, False):
                        result = simulate(cut_after=cut, counter_increment=increment,
                                          auth_ok=auth, floor_available=floor,
                                          stopped_durable=stopped)
                        cases += 1
                        diagnostic = str(result["diagnostic"])
                        outcomes[diagnostic] = outcomes.get(diagnostic, 0) + 1
                        if (result["policy"] != "STOPPED" or result["poll"] != "NO_POLL"
                                or result["delete"] != "NO_DELETE"
                                or result["ack"] != "NO_ACK"
                                or result["release"] != "BLOCKED"):
                            violations += 1
    return {"cases": cases, "violations": violations, "outcomes": outcomes,
            "release": "BLOCKED", "evidence": "SYNTHETIC_ONLY"}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="TGCM9 offline crash simulation")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--require-release", action="store_true")
    args = parser.parse_args(argv)
    summary = run_fault_matrix()
    rc = 2 if summary["violations"] else (3 if args.require_release else 0)
    if args.json:
        print(json.dumps(summary, sort_keys=True))
    else:
        print("SYNTHETIC_CASES=" + str(summary["cases"]))
        print("VIOLATIONS=" + str(summary["violations"]) + ", RELEASE_BLOCKED")
    return rc


if __name__ == "__main__":
    sys.exit(main())
