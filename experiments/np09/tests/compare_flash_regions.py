#!/usr/bin/env python3
"""Compare two private Flash images region by region without printing contents.

  compare_flash_regions.py <reference.bin> <readback.bin>

Prints MATCH/DIFF and the differing-byte count per region, plus short SHA-256
prefixes. Never prints bytes. Exit 0 only if every region compared is identical.
Offline only: it neither opens a serial port nor writes any file.
"""
import hashlib
import sys

# name, start, end (end exclusive); layout of the single-app partition table.
REGIONS = [
    ("bootloader+gap", 0x0000, 0x8000),
    ("partition_table", 0x8000, 0x9000),
    ("nvs", 0x9000, 0xF000),
    ("phy_init", 0xF000, 0x10000),
    ("factory_app_0x10000_0x100000", 0x10000, 0x100000),
]


def main(argv):
    if len(argv) != 3:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    try:
        ref = open(argv[1], "rb").read()
        got = open(argv[2], "rb").read()
    except OSError as exc:
        print(f"cannot read image: {exc}", file=sys.stderr)
        return 2
    print(f"reference {len(ref):#x} bytes, readback {len(got):#x} bytes")
    clean = True
    for name, start, end in REGIONS:
        if len(ref) < end or len(got) < end:
            print(f"{name:32s} NOT_COMPARABLE (image shorter than {end:#x})")
            clean = False
            continue
        a, b = ref[start:end], got[start:end]
        diff = sum(1 for x, y in zip(a, b) if x != y)
        verdict = "MATCH" if diff == 0 else "DIFF"
        clean &= diff == 0
        print(f"{name:32s} {verdict}  differing_bytes={diff}  "
              f"ref={hashlib.sha256(a).hexdigest()[:12]} read={hashlib.sha256(b).hexdigest()[:12]}")
    print("RESULT", "ALL_REGIONS_MATCH" if clean else "DEVIATION_OR_NOT_COMPARABLE")
    return 0 if clean else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
