# FR-01/P4 — host-only lease/drain coordinator

This directory contains NO Wi-Fi code, no ESP-IDF driver, no TLS,
no live socket, no reboot executor and no hardware-facing commands.

The model joins experiments/fr01/p3/freshness.{c,h} and
experiments/fr01/p2/drain.{c,h} under ONE serialized owner.

Safety model:
- Every call synchronizes P3 lease deadline and P2 drain state.
- No new P2 admission after P3 lease expiry, negative link/IP check,
  disconnect event, queue fault or cleanup failure.
- In-flight model tickets enter DRAINING; completion remains subject
  to P2 ticket matching and actual cleanup success precondition.
- Cancellation intent != confirmation of actual socket release.
- P3 Boolean probe results are FAKE/MODEL inputs, NOT TLS evidence.
- False/missed callbacks and positive prechecks remain TOCTOU-limited.
- Current production and diagnostic ESP32 firmware are unchanged.

Reproduce offline:

    sh experiments/fr01/p4/tests/run.sh
    P4_TSAN=1 sh experiments/fr01/p4/tests/run_independent.sh

Toolchain for optional compile-only target:

    export PATH="$HOME/esp/.idf-python311-bin:$PATH"
    . "$HOME/esp/esp-idf-v5.5.6/export.sh"
    export PATH="/usr/local/bin:$PATH"
    cd experiments/fr01/idf
    idf.py -DIDF_TARGET=esp32s3 reconfigure build size

Never run idf.py flash or reset actual hardware for this stage.
See docs/FR01_P4_DESIGN.md, docs/FR01_P4_VERIFICATION.md and
experiments/fr01/p4/tests/ORACLE.md.

This is not production-safe recovery. FR-01 remains PARTIAL/BLOCKED.
