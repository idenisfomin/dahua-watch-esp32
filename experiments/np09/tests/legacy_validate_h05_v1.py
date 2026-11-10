#!/usr/bin/env python3
"""Validate NP09/H05 real-SDK-witness UART transcript against oracle W01-W15."""
import re
import sys

REQUIRED_EVENTS = [
    ("BEGIN", r"NP09H05\|BEGIN\|v=1\|mode=real_sdk_witness"),
    ("init", r"NP09H05\|EVENT\|name=init\|status=ok"),
    ("producer_ready", r"NP09H05\|EVENT\|name=producer_ready\|status=ok"),
    ("sdk_entered", r"NP09H05\|EVENT\|name=sdk_entered\|status=witnessed"),
    ("lease_held", r"NP09H05\|EVENT\|name=lease_held\|leases=1"),
    ("stop", r"NP09H05\|EVENT\|name=stop\|status=ok"),
    ("teardown1_wait", r"NP09H05\|EVENT\|name=teardown1\|status=wait"),
    ("teardown_repeat", r"NP09H05\|EVENT\|name=teardown_repeat\|count=5\|status=wait"),
    ("post_blocked", r"NP09H05\|EVENT\|name=post_after_stop\|status=blocked"),
    ("gate_released", r"NP09H05\|EVENT\|name=gate_released"),
    ("producer_done", r"NP09H05\|EVENT\|name=producer_done"),
    ("lease_released", r"NP09H05\|EVENT\|name=lease_released\|leases=0"),
    ("teardown_final", r"NP09H05\|EVENT\|name=teardown_final"),
]

PASS_LINE = re.compile(r"NP09H05\|END\|result=pass\|sdk_entered=1\|leases_at_stop=1")
FAIL_LINE = re.compile(r"NP09H05\|END\|result=fail")


def validate(lines: list[str]) -> tuple[bool, list[str]]:
    checks: list[str] = []
    ok = True
    seen = set()

    for name, pattern in REQUIRED_EVENTS:
        found = any(re.search(pattern, line) for line in lines)
        status = "PASS" if found else "FAIL"
        if not found:
            ok = False
        checks.append(f"  {name}: {status}")
        if found:
            seen.add(name)

    pass_found = any(PASS_LINE.search(line) for line in lines)
    fail_found = any(FAIL_LINE.search(line) for line in lines)
    checks.append(f"  END_PASS: {'PASS' if pass_found else 'FAIL'}")
    checks.append(f"  END_FAIL_ABSENT: {'PASS' if not fail_found else 'FAIL'}")

    if not pass_found or fail_found:
        ok = False

    # Check ordering: sdk_entered before stop before gate_released
    indices = {}
    for i, line in enumerate(lines):
        for name, pattern in REQUIRED_EVENTS:
            if name not in indices and re.search(pattern, line):
                indices[name] = i

    order_checks = [
        ("sdk_entered", "stop"),
        ("stop", "teardown1_wait"),
        ("teardown1_wait", "gate_released"),
        ("gate_released", "producer_done"),
        ("producer_done", "lease_released"),
        ("lease_released", "teardown_final"),
    ]
    for a, b in order_checks:
        if a in indices and b in indices:
            ordered = indices[a] < indices[b]
            checks.append(f"  order_{a}_before_{b}: {'PASS' if ordered else 'FAIL'}")
            if not ordered:
                ok = False

    return ok, checks


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: validate_h05.py <uart_log_file>", file=sys.stderr)
        return 2

    with open(sys.argv[1]) as f:
        lines = f.readlines()

    ok, checks = validate(lines)
    status = "SCHEMA_OK" if ok else "SCHEMA_FAIL"
    print(f"NP09_H05_TRANSCRIPT_{status}")
    for c in checks:
        print(c)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
