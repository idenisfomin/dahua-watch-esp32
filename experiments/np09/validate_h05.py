#!/usr/bin/env python3
"""Strict validator for NP09/H05 UART transcripts.

Contract: docs/NP09_H05_VALIDATOR_ORACLE_20261108.md (frozen before this code).
It checks the *text form* only. A passing verdict never establishes that the
text came from a physical ESP32-S3; every verdict says provenance=NOT_ESTABLISHED.

  validate_h05.py <log> [--expect-elf-sha-prefix HEX]
exit 0 = schema OK, 1 = schema FAIL, 2 = usage / I/O error.
"""
import hashlib
import re
import sys

PREFIX = "NP09H05|"

# (key, allowed) pairs in mandatory order; allowed is a set of exact strings,
# which also enforces canonical decimal form (no "03", "+3", "3.0").
SCHEMA = {
    "BEGIN": [("v", {"1"}), ("mode", {"real_sdk_witness"}), ("sdk", {"5.5.6"})],
    "init": [("status", {"ok"})],
    "producer_ready": [("status", {"ok"})],
    "sdk_entered": [("status", {"witnessed"})],
    "lease_held": [("leases", {"1"})],
    "stop": [("status", {"ok"}), ("phase", {"3"})],
    "teardown1": [("status", {"wait"}), ("leases", {"1"})],
    "teardown_repeat": [("count", {"5"}), ("status", {"wait"})],
    "post_after_stop": [("status", {"blocked"})],
    "gate_released": [],
    "producer_done": [("result", {"0", "5"})],
    "lease_released": [("leases", {"0"})],
    "dispatch": [("status", {"2"}), ("hits", {"0"})],
    "teardown_final": [("status", {"5", "6"}), ("phase", {"5", "6"})],
    "retired": [("status", {"ok"})],
    "quarantined": [("status", {"ok"})],
    "END": [("result", {"pass"}), ("sdk_entered", {"1"}), ("leases_at_stop", {"1"}),
            ("teardown_wait", {"6"}), ("producer", {"0", "5"}), ("phase", {"5", "6"})],
}

COMMON = ["init", "producer_ready", "sdk_entered", "lease_held", "stop", "teardown1",
          "teardown_repeat", "post_after_stop", "gate_released", "producer_done",
          "lease_released"]
# producer result R -> (path name, event names after lease_released, final status, final phase)
PATHS = {
    "0": ("success", ["dispatch", "teardown_final", "retired"], "6", "5"),
    "5": ("quarantine", ["teardown_final", "quarantined"], "5", "6"),
}

FAULT_RE = re.compile(
    r"Guru Meditation|abort\(\) was called|assert failed|Backtrace:|rst:0x|ESP-ROM:"
    r"|panic'ed|Fatal exception|CORRUPT HEAP|Task watchdog got triggered|Brownout")
APP_MAIN_RE = re.compile(r"Calling app_main\(\)")
ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")
ELF_RE = re.compile(r"app_init: ELF file SHA256:\s+([0-9a-f]+)")

RULES = ["A01", "A02", "A03", "A04", "A05", "A06", "A07", "A08", "A09", "A10",
         "A11", "A12", "A15"]


def _norm(line):
    if line.endswith("\n"):
        line = line[:-1]
    if line.endswith("\r"):
        line = line[:-1]
    return line


def _parse(line):
    """Return (kind, name, [(key, value)]) or raise ValueError."""
    parts = line.split("|")
    kind = parts[1] if len(parts) > 1 else ""
    if kind == "EVENT":
        if len(parts) < 3 or not parts[2].startswith("name="):
            raise ValueError("EVENT without name=")
        name, fields = parts[2][5:], parts[3:]
    elif kind in ("BEGIN", "END"):
        name, fields = kind, parts[2:]
    else:
        raise ValueError(f"unknown record kind {kind!r}")
    kv = []
    for field in fields:
        key, sep, value = field.partition("=")
        if not sep or not key:
            raise ValueError(f"malformed field {field!r}")
        kv.append((key, value))
    return kind, name, kv


def validate(lines, expect_elf_prefix=None):
    """Return (ok, report). `lines` may carry terminators."""
    problems = {r: [] for r in RULES}
    raw = [_norm(x) for x in lines]

    # A05/A06: classify significant lines and reject stray / non-ASCII ones.
    sig = []
    for n, line in enumerate(raw):
        if line.startswith(PREFIX):
            if any(not (0x20 <= ord(c) <= 0x7E) for c in line):
                problems["A06"].append(f"line {n}: non-printable or non-ASCII character")
            sig.append((n, line))
        elif "NP09H05" in line:
            problems["A05"].append(f"line {n}: NP09H05 not at line start (prefixed/glued record)")

    # A01/A08: BEGIN, END, bounds.
    kinds = [l.split("|")[1] if l.count("|") else "" for _, l in sig]
    if kinds.count("BEGIN") != 1:
        problems["A01"].append(f"BEGIN count {kinds.count('BEGIN')} != 1")
    if kinds.count("END") != 1:
        problems["A01"].append(f"END count {kinds.count('END')} != 1")
    if kinds and kinds[0] != "BEGIN":
        problems["A01"].append("first record is not BEGIN")
    if kinds and kinds[-1] != "END":
        problems["A01"].append("last record is not END (event after END or END missing)")
    if not sig:
        problems["A08"].append("no NP09H05 records (empty log)")
    elif "END" not in kinds:
        problems["A08"].append("no END record (truncated log)")

    # A07: panic/reset markers from BEGIN to end of log; repeated app_main().
    begin_at = next((n for n, l in sig if l.startswith(PREFIX + "BEGIN")), None)
    if begin_at is not None:
        for n in range(begin_at + 1, len(raw)):
            line = ANSI_RE.sub("", raw[n])
            if FAULT_RE.search(line):
                problems["A07"].append(f"line {n}: fault/reset marker after BEGIN")
            if APP_MAIN_RE.search(line):
                problems["A07"].append(f"line {n}: app_main() restarted after BEGIN")

    # Parse records; per-record schema (A03/A04/A09/A10).
    records = []
    for n, line in sig:
        if "status=fail" in line or "result=fail" in line or "reason=" in line:
            problems["A09"].append(f"line {n}: failure record")
        try:
            kind, name, kv = _parse(line)
        except ValueError as exc:
            problems["A03"].append(f"line {n}: {exc}")
            continue
        schema = SCHEMA.get(name)
        if schema is None:
            problems["A02"].append(f"line {n}: unknown record {name!r}")
            continue
        keys = [k for k, _ in kv]
        want = [k for k, _ in schema]
        if keys != want:
            problems["A03"].append(f"line {n}: {name} keys {keys} != {want}")
            continue
        for (key, value), (_, allowed) in zip(kv, schema):
            if value not in allowed:
                rule = "A10" if name == "BEGIN" else "A04"
                problems[rule].append(f"line {n}: {name}.{key}={value!r} not in {sorted(allowed)}")
        records.append((n, kind, name, dict(kv)))

    events = [r for r in records if r[1] == "EVENT"]
    names = [r[2] for r in events]
    by_name = {}
    for r in events:
        by_name.setdefault(r[2], []).append(r)
    end = next((r for r in records if r[1] == "END"), None)

    # A02/A11: path and exact event sequence.
    path = None
    done = by_name.get("producer_done")
    if done and done[0][3].get("result") in PATHS:
        path = done[0][3]["result"]
        expected = COMMON + PATHS[path][1]
        if names != expected:
            for i in range(max(len(names), len(expected))):
                got = names[i] if i < len(names) else "<end>"
                exp = expected[i] if i < len(expected) else "<end>"
                if got != exp:
                    problems["A02"].append(
                        f"event #{i}: got {got!r}, expected {exp!r} (path {PATHS[path][0]})")
                    break
        final = by_name.get("teardown_final")
        if final:
            if final[0][3].get("status") != PATHS[path][2]:
                problems["A11"].append("teardown_final.status inconsistent with producer result")
            if final[0][3].get("phase") != PATHS[path][3]:
                problems["A11"].append("teardown_final.phase inconsistent with producer result")
        if end:
            if end[3].get("producer") != path:
                problems["A11"].append("END.producer != producer_done.result")
            if final and end[3].get("phase") != final[0][3].get("phase"):
                problems["A11"].append("END.phase != teardown_final.phase")
    else:
        problems["A11"].append("producer_done missing or invalid: path not determinable")
        if names != COMMON + PATHS["0"][1] and names != COMMON + PATHS["5"][1]:
            problems["A02"].append("event sequence matches neither success nor quarantine path")

    # A12: cross-field consistency of END with intermediate events.
    if end and all(k in by_name for k in ("lease_held", "teardown1", "teardown_repeat")):
        held = by_name["lease_held"][0][3].get("leases")
        if not (end[3].get("leases_at_stop") == held == by_name["teardown1"][0][3].get("leases")):
            problems["A12"].append("leases_at_stop / lease_held / teardown1.leases disagree")
        count = by_name["teardown_repeat"][0][3].get("count")
        if count is None or end[3].get("teardown_wait") != str(1 + int(count)):
            problems["A12"].append("END.teardown_wait != 1 + teardown_repeat.count")
        if ("sdk_entered" in by_name) != (end[3].get("sdk_entered") == "1"):
            problems["A12"].append("END.sdk_entered inconsistent with sdk_entered event")
    elif end:
        problems["A12"].append("cannot cross-check END: required events missing")
    else:
        problems["A12"].append("cannot cross-check: END missing")

    # A15: optional banner consistency with the built ELF (still forgeable).
    elf_state = "not_checked"
    if expect_elf_prefix is not None:
        banner = None
        for line in raw:
            m = ELF_RE.search(ANSI_RE.sub("", line))
            if m:
                banner = m.group(1)
        if banner is None:
            elf_state = "missing"
            problems["A15"].append("no 'ELF file SHA256' banner in log")
        elif not (banner.startswith(expect_elf_prefix) or expect_elf_prefix.startswith(banner)):
            elf_state = "mismatch"
            problems["A15"].append("ELF SHA256 banner does not match expected prefix")
        else:
            elf_state = "match"

    ok = not any(problems.values())
    report = []
    for rule in RULES:
        if rule == "A15" and expect_elf_prefix is None:
            report.append("  A15: NOT_CHECKED (no --expect-elf-sha-prefix)")
        elif problems[rule]:
            report.append(f"  {rule}: FAIL " + "; ".join(problems[rule][:3]))
        else:
            report.append(f"  {rule}: PASS")
    report.insert(0, "path=" + (PATHS[path][0] if path else "unknown")
                  + " provenance=NOT_ESTABLISHED elf_banner=" + elf_state)
    return ok, report


def main(argv):
    args = argv[1:]
    prefix = None
    if "--expect-elf-sha-prefix" in args:
        i = args.index("--expect-elf-sha-prefix")
        if i + 1 >= len(args):
            print("usage: validate_h05.py <log> [--expect-elf-sha-prefix HEX]", file=sys.stderr)
            return 2
        prefix = args[i + 1].lower()
        del args[i:i + 2]
    if len(args) != 1:
        print("usage: validate_h05.py <log> [--expect-elf-sha-prefix HEX]", file=sys.stderr)
        return 2
    try:
        with open(args[0], "rb") as handle:
            data = handle.read()
    except OSError as exc:
        print(f"cannot read log: {exc}", file=sys.stderr)
        return 2
    text = data.decode("utf-8", errors="surrogateescape")
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    ok, report = validate(lines, prefix)
    verdict = "SCHEMA_OK" if ok else "SCHEMA_FAIL"
    digest = hashlib.sha256(data).hexdigest()[:12]
    print(f"NP09_H05_TRANSCRIPT_{verdict} {report[0]} log_sha256={digest}")
    print("\n".join(report[1:]))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
