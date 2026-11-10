#!/usr/bin/env python3
"""NP09/H03 strict serial schema, never hardware provenance attestation."""
from __future__ import annotations

import pathlib
import sys

MAX_BYTES = 65536
MAX_LINE = 256
PREFIX = "NP09H03|"
EXPECTED = (
    ("BEGIN", {"v": "1", "mode": "late_producer", "sdk": "5.5.6"}),
    ("EVENT", {"name": "open", "status": "ok"}),
    ("EVENT", {"name": "dispatch", "status": "ok", "hits": "1"}),
    ("EVENT", {"name": "worker_ready", "status": "ok"}),
    ("EVENT", {"name": "park", "status": "ok"}),
    ("EVENT", {"name": "stop", "status": "ok"}),
    ("EVENT", {"name": "late_stop", "status": "blocked", "hits": "1"}),
    ("EVENT", {"name": "retire", "status": "retired"}),
    ("EVENT", {"name": "late_retire", "status": "blocked", "hits": "1"}),
    ("END", {"result": "pass", "hits": "1"}),
)


class H03TranscriptError(ValueError):
    pass


def validate_text(text: str) -> None:
    records = []
    for raw in text.splitlines():
        line = raw.strip()
        if not line.startswith(PREFIX):
            continue
        if len(line) > MAX_LINE:
            raise H03TranscriptError("oversized frame")
        parts = line.split("|")
        if len(parts) < 3 or parts[0] != "NP09H03":
            raise H03TranscriptError("broken frame")
        fields = {}
        for field in parts[2:]:
            if field.count("=") != 1:
                raise H03TranscriptError("malformed field")
            key, value = field.split("=", 1)
            if not key.isascii() or not key.replace("_", "").isalnum() or not value:
                raise H03TranscriptError("invalid key/value")
            if key in fields:
                raise H03TranscriptError("duplicate field")
            fields[key] = value
        records.append((parts[1], fields))
        if len(records) > len(EXPECTED):
            raise H03TranscriptError("extra frames")
    if tuple(records) != EXPECTED:
        raise H03TranscriptError("sequence/content mismatch")


def validate_file(path: pathlib.Path) -> None:
    if path.stat().st_size > MAX_BYTES:
        raise H03TranscriptError("capture oversized")
    validate_text(path.read_text(encoding="utf-8"))


def main(args: list[str]) -> int:
    if len(args) != 2:
        print("Usage: validate_h03.py CAPTURE", file=sys.stderr)
        return 2
    try:
        validate_file(pathlib.Path(args[1]))
    except (OSError, UnicodeError, H03TranscriptError) as exc:
        print("TRANSCRIPT_REJECTED: " + str(exc), file=sys.stderr)
        return 1
    print("TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
