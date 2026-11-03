# Independent N2A oracle — before implementation

Live M1 state must NEVER advance until a trusted commit receipt.
Use a different static scratch M1 object to stage operations.
Mock callback success is NOT durable NVS proof.
Reboot via mock restored state verifies model semantics only.
External callback failure must not mutate live M1 baseline,
pending head or retry state. No actual Flash, secrets or hardware.
Two alerts demand two persisted ACKs, and the second moves baseline.
Current M2B integration still needs an actual gated commit path.
