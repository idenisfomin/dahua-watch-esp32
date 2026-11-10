#!/usr/bin/env python3
"""TGCM10: canonical HMAC receipt demo, exclusively for synthetic host tests.

This is NOT a secure-element driver, a factory-signed receipt, an attestation
protocol, or a way to grant production admission. Neither issuing nor
verifying a MAC proves the external counter is monotonic or independent.
No device, network, NVS or filesystem APIs are used.
"""
from __future__ import annotations

import hashlib
import hmac
import re
import struct
from dataclasses import dataclass

DOMAIN = b"DahuaGuard/TGCM10/mock-only/receipt/v1\x00"
UINT64_MAX = (1 << 64) - 1
ID_RE = re.compile(r"[A-Z0-9_-]{1,64}\Z", re.ASCII)
MAX_SNAPSHOT = 4096
FIELD_BYTES = 32


@dataclass(frozen=True)
class MockReceipt:
    device_id: str
    witness_id: str
    generation: int
    floor_generation: int
    state_digest: bytes
    challenge: bytes
    mac: bytes


def _id(value: object) -> bool:
    return type(value) is str and ID_RE.fullmatch(value) is not None


def _count(value: object) -> bool:
    return type(value) is int and 1 <= value <= UINT64_MAX


def _blob(value: object, size: int) -> bool:
    return type(value) is bytes and len(value) == size


def _snapshot(value: object) -> bool:
    return type(value) is bytes and 1 <= len(value) <= MAX_SNAPSHOT


def _key(value: object) -> bool:
    return _blob(value, FIELD_BYTES)


def _well_formed(receipt: object) -> bool:
    return (type(receipt) is MockReceipt
            and _id(receipt.device_id) and _id(receipt.witness_id)
            and _count(receipt.generation) and _count(receipt.floor_generation)
            and _blob(receipt.state_digest, FIELD_BYTES)
            and _blob(receipt.challenge, FIELD_BYTES)
            and _blob(receipt.mac, FIELD_BYTES))


def _message(receipt: MockReceipt) -> bytes:
    """Length-prefixed fields and fixed-width numbers; not production wire ABI."""
    d = receipt.device_id.encode("ascii")
    w = receipt.witness_id.encode("ascii")
    return (DOMAIN
            + struct.pack(">H", len(d)) + d
            + struct.pack(">H", len(w)) + w
            + struct.pack(">QQ", receipt.generation, receipt.floor_generation)
            + receipt.state_digest + receipt.challenge)


def _result(diagnostic: str) -> dict[str, str]:
    return {
        "diagnostic": diagnostic, "policy": "STOPPED",
        "poll": "NO_POLL", "delete": "NO_DELETE",
        "ack": "NO_ACK", "release": "BLOCKED",
        "evidence": "SYNTHETIC_ONLY",
    }


def make_mock_receipt(*, device_id: object, witness_id: object,
                      generation: object, floor_generation: object,
                      snapshot: object, challenge: object,
                      mock_key: object) -> MockReceipt:
    """Synthetic in-process witness only, with caller-supplied MOCK key."""
    if (not _id(device_id) or not _id(witness_id)
            or not _count(generation) or not _count(floor_generation)
            or not _snapshot(snapshot) or not _blob(challenge, FIELD_BYTES)
            or not _key(mock_key)):
        raise ValueError("invalid synthetic receipt input")
    unsigned = MockReceipt(
        device_id=device_id, witness_id=witness_id,
        generation=generation, floor_generation=floor_generation,
        state_digest=hashlib.sha256(snapshot).digest(),
        challenge=challenge, mac=bytes(FIELD_BYTES),
    )
    tag = hmac.new(mock_key, _message(unsigned), hashlib.sha256).digest()
    return MockReceipt(
        device_id=unsigned.device_id, witness_id=unsigned.witness_id,
        generation=unsigned.generation, floor_generation=unsigned.floor_generation,
        state_digest=unsigned.state_digest, challenge=unsigned.challenge, mac=tag,
    )


def verify_model(receipt: object, *, snapshot: object,
                 expected_device_id: object, expected_witness_id: object,
                 expected_challenge: object, observed_mock_floor: object,
                 mock_key: object) -> dict[str, str]:
    """Verify computations, NEVER authorize state access or device operations.

    observed_mock_floor is caller-supplied and NOT an authenticated hardware
    read. A replay of the entire old tuple can still pass this test.
    """
    if (not _well_formed(receipt) or not _snapshot(snapshot)
            or not _id(expected_device_id) or not _id(expected_witness_id)
            or not _blob(expected_challenge, FIELD_BYTES)
            or not _key(mock_key)
            or (observed_mock_floor is not None
                and not _count(observed_mock_floor))):
        return _result("INVALID_INPUT")
    if observed_mock_floor is None:
        return _result("FLOOR_UNAVAILABLE_MODEL")
    if (receipt.device_id != expected_device_id
            or receipt.witness_id != expected_witness_id
            or not hmac.compare_digest(receipt.challenge, expected_challenge)):
        return _result("CONTEXT_MISMATCH")
    actual_digest = hashlib.sha256(snapshot).digest()
    if not hmac.compare_digest(receipt.state_digest, actual_digest):
        return _result("DIGEST_MISMATCH")
    if (receipt.generation != receipt.floor_generation
            or receipt.floor_generation != observed_mock_floor):
        return _result("COUNTER_MISMATCH")
    computed = hmac.new(mock_key, _message(receipt), hashlib.sha256).digest()
    if not hmac.compare_digest(computed, receipt.mac):
        return _result("MAC_MISMATCH")
    return _result("MODEL_MATCH")
