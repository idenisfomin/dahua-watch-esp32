#!/usr/bin/env python3
"""Strict NP09 serial transcript schema validator.

Success is ONLY syntactic/semantic consistency of a text log. A log can
be forged: do not infer physical hardware execution or security proof.
No secrets, device identifiers or network access are required.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

MAX_LOG_BYTES = 1024 * 1024
MAX_LINE = 512
PREFIX = "NP09|"
EVENT_ORDER = ("open", "post", "dispatch", "park", "stop", "retire")
NUMBER_FIELDS = (
    "heap_internal", "heap_total", "heap_min_total",
    "largest_internal", "stack_free"
)
_FIELD_RE = re.compile(r"^[a-z][a-z0-9_]*$")
_INTEGER_RE = re.compile(r"^[0-9]+$")


class TranscriptError(ValueError):
    """A log is incomplete, malformed, or describes failed execution."""


def _parse(line: str) -> tuple[str, dict[str, str]]:
    if len(line) > MAX_LINE:
        raise TranscriptError("oversized NP09 log line")
    parts = line.split("|")
    if len(parts) < 3 or parts[0] != "NP09":
        raise TranscriptError("bad NP09 frame")
    kind = parts[1]
    if kind not in {"BEGIN", "METRIC", "EVENT", "END"}:
        raise TranscriptError("unknown record type")
    fields: dict[str, str] = {}
    for part in parts[2:]:
        if part.count("=") != 1:
            raise TranscriptError("malformed key=value field")
        key, value = part.split("=", 1)
        if not _FIELD_RE.fullmatch(key) or not value:
            raise TranscriptError("invalid field name/value")
        if key in fields:
            raise TranscriptError("duplicate field")
        fields[key] = value
    return kind, fields


def _exact(fields: dict[str, str], expected: set[str]) -> None:
    if set(fields) != expected:
        raise TranscriptError("missing or unknown fields")


def _positive_decimal(value: str) -> int:
    if not _INTEGER_RE.fullmatch(value):
        raise TranscriptError("not a decimal nonnegative integer")
    number = int(value)
    if not (0 < number <= 0xFFFFFFFF):
        raise TranscriptError("invalid nonzero metric")
    return number


def validate_text(log: str) -> None:
    """Validate the single-loop transcript; return None on schema success.

    Does NOT attest device origin or that FreeRTOS/TLS are safe.
    Raises TranscriptError on any mismatch.
    """
    frames: list[tuple[str, dict[str, str]]] = []
    for line in log.splitlines():
        line = line.strip()
        if not line.startswith(PREFIX):
            continue  # ROM boot output and serial monitor noise.
        frames.append(_parse(line))
        if len(frames) > 12:
            raise TranscriptError("too many NP09 frames")

    if len(frames) != 10:
        raise TranscriptError("incorrect number of NP09 frames")
    kind, fields = frames[0]
    if kind != "BEGIN":
        raise TranscriptError("missing BEGIN")
    _exact(fields, {"v", "run", "sdk"})
    if fields != {"v": "1", "run": "single_loop", "sdk": "5.5.6"}:
        raise TranscriptError("unsupported version, mode or SDK")

    for index, stage in ((1, "before"), (8, "after")):
        kind, fields = frames[index]
        if kind != "METRIC":
            raise TranscriptError("missing METRIC")
        _exact(fields, {"stage", *NUMBER_FIELDS})
        if fields["stage"] != stage:
            raise TranscriptError("wrong METRIC stage")
        metrics = {name: _positive_decimal(fields[name]) for name in NUMBER_FIELDS}
        if metrics["largest_internal"] > metrics["heap_internal"]:
            raise TranscriptError("invalid internal largest heap block")
        if metrics["heap_min_total"] > metrics["heap_total"]:
            raise TranscriptError("invalid total heap low watermark")

    for index, expected in enumerate(EVENT_ORDER, start=2):
        kind, fields = frames[index]
        if kind != "EVENT":
            raise TranscriptError("missing EVENT")
        if expected == "dispatch":
            _exact(fields, {"name", "status", "hits", "callback_owner"})
            if fields["hits"] != "1" or fields["callback_owner"] != "1":
                raise TranscriptError("callback count/identity error")
        else:
            _exact(fields, {"name", "status"})
        if fields["name"] != expected:
            raise TranscriptError("wrong event order")
        if fields["status"] != ("retired" if expected == "retire" else "ok"):
            raise TranscriptError("stage failed or wrong status")

    kind, fields = frames[9]
    if kind != "END":
        raise TranscriptError("missing END")
    _exact(fields, {"result", "hits"})
    if fields != {"result": "pass", "hits": "1"}:
        raise TranscriptError("failed or inconsistent END")


def validate_file(path: Path) -> None:
    if path.stat().st_size > MAX_LOG_BYTES:
        raise TranscriptError("log exceeds maximum size")
    validate_text(path.read_text(encoding="utf-8"))


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print("Usage: validate_transcript.py CAPTURE.txt", file=sys.stderr)
        return 2
    try:
        validate_file(Path(argv[1]))
    except (TranscriptError, OSError, UnicodeError) as exc:
        print(f"TRANSCRIPT_REJECTED: {exc}", file=sys.stderr)
        return 1
    print("TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
