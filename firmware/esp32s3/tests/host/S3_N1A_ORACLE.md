# Independent offline oracle S3-N1A (written before source)

- No real pairing, storage encryption, device identity, CSPRNG, TLS,
  GPIO, Flash or network actions in this milestone.
- Fixed 16-byte nonzero device identity; missing identity fails.
- Only physical-entry hint begins a maintenance window (NOT security proof).
- Session epoch increases; nonce cannot be all zero; TTL bounded.
- No verifier or denied proof blocks progress; max 3 failures.
- Stage only schema 1 + sequential generation and safe nonsecret
  references; endpoint must not include URL/path/credentials.
- Write and readback mocks both needed; failure never ACTIVATES.
- Session expiry/clock rollback/overflow fail closed.
- LIVE approval is NOT granted by host mock callback success.
- Existing app_main remains diagnostic, all passwords/tokens remain
  outside code, Flash, network and logs.
