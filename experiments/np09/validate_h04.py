#!/usr/bin/env python3
"""NP09/H04 transcript validation. Validates format ONLY, not device provenance."""
import pathlib
import sys

PREFIX = "NP09H04|"
EXPECTED = [
    "NP09H04|BEGIN|v=1|mode=round_robin|sdk=5.5.6",
    "NP09H04|EVENT|name=ready|producers=4|cores=2",
    *(
        f"NP09H04|EVENT|name=wave|n={n}|accepted={4*n}|hits={4*n}|rejected=0"
        for n in range(1, 9)
    ),
    "NP09H04|EVENT|name=park|status=ok",
    "NP09H04|EVENT|name=stop|status=ok|leases=0",
    "NP09H04|EVENT|name=late|status=blocked|count=4|hits=32",
    "NP09H04|EVENT|name=retire|status=retired",
    "NP09H04|END|result=pass|accepted=32|rejected=4|hits=32|cores=2",
]
MAX_BYTES = 65536

class H04Error(ValueError):
    pass

def validate_text(text):
    frames=[]
    for line in text.splitlines():
        frame=line.strip()
        if not frame.startswith(PREFIX):
            continue
        if len(frame)>256:
            raise H04Error("frame oversized")
        parts=frame.split("|")
        if len(parts)<3 or parts[0]!="NP09H04" or parts[1] not in ("BEGIN","EVENT","END"):
            raise H04Error("invalid frame")
        seen=set()
        for field in parts[2:]:
            if field.count("=")!=1:
                raise H04Error("malformed field")
            k,v=field.split("=",1)
            if not k or not v or not k.replace("_","").isalnum() or k in seen:
                raise H04Error("invalid/duplicate field")
            seen.add(k)
        frames.append(frame)
        if len(frames)>len(EXPECTED):
            raise H04Error("extra frames")
    if frames!=EXPECTED:
        raise H04Error("sequence/content mismatch")

def validate_file(path):
    path=pathlib.Path(path)
    if path.stat().st_size>MAX_BYTES:
        raise H04Error("oversized log")
    validate_text(path.read_text(encoding="utf-8"))

def main(argv):
    if len(argv)!=2:
        print("Usage: validate_h04.py CAPTURE",file=sys.stderr)
        return 2
    try:
        validate_file(argv[1])
    except (OSError,UnicodeError,H04Error) as exc:
        print("TRANSCRIPT_REJECTED: "+str(exc),file=sys.stderr)
        return 1
    print("TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)")
    return 0

if __name__=="__main__":
    raise SystemExit(main(sys.argv))
