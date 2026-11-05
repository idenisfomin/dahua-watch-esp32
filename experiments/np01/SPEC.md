# NP-01 — host-only TCP/TLS lifecycle ownership (design before implementation)

Date: 2026-11-05. Scope: pure C, single serialized owner, max 8 operations, no sockets, Wi-Fi, TLS, ESP-IDF APIs, threads, timers, allocation, side effects or firmware integration.

## Provenance / baseline deviation
Requested baseline: branch `lab/np00-np02-host-20261105`, commit `0aa43a3`.
On Mac these refs were absent locally and in the advertised remote heads as of inspection. Actual clean checkout was `lab/s3-tgcm10-receipt-contract-offline-20261105` at `6264e6e`. This experiment is isolated in a new branch based on `6264e6e`; it does **not** claim NP-01.1 ancestry or implementation.

## Motivation / separation
FR-01/P2-P6 already model Wi-Fi/lifecycle control and mock resources. NP-01 adds an intentionally narrower *application transport-operation ledger*: operation-specific owner id, generation/epoch, serial, cancellation intent, confirmation of actual retirement, fail-closed quarantine. It neither replaces P6 nor opens real network connections. Current S3 HTTPS adapters call `esp_http_client_close` and `esp_http_client_cleanup` without examining results and have no shared cancellation ownership protocol. Those adapters are **not modified**.

## State contract
- OFFLINE after one boot-time initialization (no active operations); ONLINE only after an **external** verified-ready assertion. Wi-Fi CONNECTED/GOT_IP events alone are insufficient proof of TLS/session freshness.
- Starting an operation in ONLINE gives a ticket `{epoch, serial, owner_id}`; nonzero IDs, exact match and a bounded slot are mandatory. No queue or transport re-use is implemented.
- A link-loss event synchronously shuts admission and transitions to DRAINING if any operations exist. Each live ticket yields at most one cancellation *intent*. An intent never proves termination or cleanup.
- A matching completion removes an operation **only** with an externally supplied positive confirmation of resource retirement. A success in DRAINING is dropped, never reported as current. A matching ambiguous outcome or unconfirmed cleanup enters sticky QUARANTINED.
- The final confirmed retirement transitions DRAINING -> OFFLINE. A new verified-ready assertion can then open strictly increasing epoch. Until then reconnect is blocked. No operation can be admitted or epoch begun in QUARANTINED.
- A valid timeout or cancellation-dispatch failure quarantines the entire ledger. Stale or duplicate callbacks are ignored by exact ticket matching and cannot retire other operations.
- Epoch/serial overflow quarantines rather than wrapping. Invalid arguments reject without allocating a slot. Single owner calls all APIs serially; asynchronous producers must go through a future serialized queue. No lock or memory barrier exists here.

## Outcome semantics
A positive `retired=true` is a simulated host assertion of finished task, freed handle(s), callbacks quiesced, and no outstanding references; it is **not proof** for ESP-IDF. `KNOWN_SUCCESS` is a verified operation result, `KNOWN_NO_EFFECT` is an externally justified proof the operation produced no remote effect; anything else, including timeout or unknown outcome, is `AMBIGUOUS` and quarantines. For side-effecting calls, even a response does not imply a stable application state; duplicate retries are not provided or automatically authorized. On reboot ticket serials are RAM-only: durable exactly-once semantics and cross-reset deduplication are **out of scope**.

## Integration gates, not satisfied
- Prove real TCP/TLS/HTTP cancellation and task/handle teardown for ESP-IDF v5.5.6. Inspect concurrency and resource lifetime, including close/cleanup failures; do not equate API return ESP_OK with end-to-end cleanup proof without tests.
- Supply fresh connection-bound auth/time/IP/hostname proof, serialization between Wi-Fi loss and operation admit, callback quiescence and overflow behavior.
- Verify connection states and errors on physical S3, power-failure, heap/stack and OTA/reboot behavior; integrate only after separate security review.
- No Dahua mutations, auto-delete, credential handling or network calls. Production admission remains blocked.

## Hardening found during review (post-oracle)
`tp_init` now requires a zero-initialized owner and explicitly rejects a
second call while the object remains initialized, including DRAINING and
QUARANTINED. S01-S03 are supplementary tests added after the original oracle;
original N01-N30 expectations were not changed. This guard cannot defend
against an arbitrary caller destroying/zeroing the owner memory and is not
a durable or device-bound barrier across reboot.
