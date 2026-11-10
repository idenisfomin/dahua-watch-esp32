# FR-01/P5 — isolated FreeRTOS queue + host Network Owner

Scope: test-only, no production/diagnostic wiring. P5 is NOT real
no-reboot Wi-Fi recovery.

- owner.{c,h}: pure-C single-owner model: CONNECT_INTENT, ACK deadline,
  bounded retry backoff, P4 lease+drain, CANCEL_INTENT ticket. It never
  calls esp_wifi_connect or closes any socket.
- rtos_bridge.{c,h}: experimental FreeRTOS queue using static allocation,
  16 entries, zero-wait send/receive, C11 atomic sticky overflow.
  Producer callbacks do not mutate the owner directly; only a
  separately scheduled owner task may call p5_rtos_pump.
- tests/stubs/: local pthread-mutex queue simulator. These headers are
  never compiled into ESP-IDF binary; real SDK headers are used there.

Host checks from repository root:

    sh experiments/fr01/p5/tests/run.sh
    P5_TSAN=1 sh experiments/fr01/p5/tests/run_bridge.sh

ESP-IDF compile ONLY (NEVER FLASH this experimental target):

    export PATH="$HOME/esp/.idf-python311-bin:$PATH"
    . "$HOME/esp/esp-idf-v5.5.6/export.sh"
    export PATH="/usr/local/bin:$PATH"
    cd experiments/fr01/idf
    idf.py -DIDF_TARGET=esp32s3 reconfigure build size

Unimplemented obligations:
- Actual owner FreeRTOS task and bounded periodic wakeup guarantee.
- Wi-Fi connect executor and SDK lifecycle/provenance correctness.
- Actual TCP/TLS/RPC cancellation + verified resource retirement.
- Authenticated connection-bound TLS verifier and challenge.
- AP recovery/HIL, queue behavior under physical timing, crash tests.

NOTICE: P5 bridge (p5_rtos) object must be zero initialized and retained
boot-long. The adapter intentionally has NO delete/re-init operation
because callback quiescence/unregister correctness is not established.
Posting API is task-context only and NOT safe for an ISR. All P5 core
entry points must be invoked by a single owner task. Producer access
only through p5_rtos_post. No hardware operations are triggered.
