# NP-03 — isolated ESP-IDF HTTP handle lifetime bridge (design frozen before code)

Date: 2026-11-05. Baseline: clean NP-02 branch at commit `7828f82`. New laboratory branch: `lab/np03-http-sdk-lifetime-host-20261105`.

## Verified foundations

- NP-01 is a RAM-only `tp_owner` with exact `{epoch,serial,owner_id}` tickets. NP-02 is a host evidence state machine, not a real resource-retirement witness.
- Examined local ESP-IDF v5.5.6 at `~/esp/esp-idf-v5.5.6` and `esp_http_client.h`/`esp_http_client.c`.
  - `esp_http_client_perform` is blocking by default; the SDK warns against simultaneous use of the same handle.
  - `esp_http_client_cancel_request` closes the socket and opens a **new** one. Its return code is not retirement proof.
  - `esp_http_client_close` returns a status and can dispatch HTTP disconnect events.
  - `esp_http_client_cleanup` calls close internally, ignores its return code, frees the handle and can return ESP_OK. Therefore cleanup==ESP_OK alone cannot prove that prior close succeeded.
- Official ESP-IDF API: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html
- Existing ESP32-S3 HTTPS adapters remain unchanged. No code in this experiment is called from `app_main`.

## Goal and deliberately narrow scope

Build an **isolated one-shot synchronous HTTP handle owner** with a mockable function table, plus a thin source file using the actual ESP-IDF v5.5.6 API declarations. Host mocks exercise failures of init, perform, application-level classification, close and cleanup, verify call counts/order and enforce NP-02 retirement gating.

This is NOT a verified FreeRTOS worker, cancellation mechanism, TLS stack, usable Telegram/Dahua client or Wi-Fi reconnect implementation. A real runtime requires separate task ownership and callback quiescence evidence.

## Data flow and actor ownership

1. The serialized owner initializes one zeroed `np03_executor` bound to an initialized NP-02 gate. NP-01/02 are initialized separately.
2. The serialized owner calls `tp_start`, immediately `np02_attach`, then `np03_bind` before any network execution. All three must succeed; failure **before external I/O** cannot silently launch an operation.
3. An exact ticket occupies one of `TP_MAX_OPS=8` slots. No duplicate bind, no reuse of an active slot, no new operation on stale ticket. The caller never receives a raw slot pointer.
4. `np03_run_once` is single-shot. It must execute only when the owner remains ONLINE and `tp_can_send` is true. It synchronously invokes backend `init`, then `perform` and `classify` (only after successful perform), then `close` and `cleanup` **once each** for a non-NULL handle. After cleanup the handle is poisoned locally; no retry or second use.
5. Backend return code `0` means success for individual API calls. Classification `TP_KNOWN_SUCCESS` or `TP_KNOWN_NO_EFFECT` can only come from an external application response verifier, **not** merely HTTP 200 or ESP_OK. Any other status is ambiguous.
6. Only success of `perform` + valid classifier allows the model to emit NP-02 `IO_RETURN`. `CLOSE_OK` and `CLEANUP_OK` are sent in strict order **only after** observing successful return codes. If any step fails, invoke `np02_witness_error`, but still perform best-effort close+cleanup once when a handle exists. Failure is sticky QUARANTINED.
7. Even with success in the first three stages, `np03_run_once` returns `AWAIT_EXTERNAL_PROOFS` and NEVER emits `WORKER_EXITED`, `CALLBACKS_QUIESCED` or calls `np02_publish`.
8. Separate owner-only methods accept explicit *host assertions* that worker is joined and callbacks are quiesced; only then may the serialized owner publish. A true FreeRTOS join, event-loop drain, or callback-unregister barrier is NOT IMPLEMENTED.
9. On lost Wi-Fi, caller must synchronize the event before accepting/starting more work. There is no concurrent callback queue in NP-03. If already DRAINING before `run_once`, no SDK calls and fail-closed quarantine because no full retirement witness is available. A sudden loss during blocking perform cannot be detected here.
10. No automatic retry, replay, handle re-use or re-initialization. No secrets or production credentials.

## Real ESP-IDF typed bridge constraints

`sdk_http_port.c` includes real `esp_http_client.h` and exposes typed callbacks for `esp_http_client_init`, `esp_http_client_perform`, `esp_http_client_close`, `esp_http_client_cleanup`. It must **not** invoke `esp_http_client_cancel_request`.
Before initialization, require explicit `https://` URL, certificate PEM or certificate bundle callback, `skip_cert_common_name_check=false` and `is_async=false`. This is a limited configuration precheck, **not** proof of a valid chain, correct hostname, RTC, CA provenance, token secrecy, or successful TLS.
The SDK-port classifier must return `TP_AMBIGUOUS` until a separate, reviewed Dahua/Telegram application-level response verifier exists. Thus the real SDK port cannot claim end-to-end completion or authorize side effects.

Host tests compile the same SDK bridge against a **header mock of the exact referenced API surface**, independently compile against the real ESP-IDF v5.5.6 header in a separate isolated ESP-IDF build target. Real networking must never execute in either test.

## Acceptance, limitations and threats

- First commit this contract and its independent fault oracle before C code.
- Run host unit + negative scenarios with ASan/UBSan and Clang analyzer, static API/symbol checks and target compile-only build. Independently verify that cleanup is invoked exactly once per initialized handle and no API is invoked after it.
- Existing NP-01, NP-02, FR-01/TGCM host regression and diagnostic S3 compile (if run) must be reported separately from NP-03.
- Persistent QUARANTINED is RAM-only. No task join, true callback quiescence, queue overflow producer, durable epoch, or physical TCP/TLS drain is proven. `np03_run_once` is synchronous, not an interruptible worker.
- Hardware, eFuse, Flash, OTA, Wi-Fi, Dahua, Telegram, and real network calls are strictly out of scope.
- Target outcome may only be **HOST MOCK VERIFIED / SDK COMPILE-ONLY**, **HIL NOT RUN**, **PRODUCTION BLOCKED**.

## Security review (supplement after frozen oracle)
- During synchronous backend execution the owner has `busy=true`. An
  attempted re-entry into NP-03 from its callback forces QUARANTINED;
  best-effort close+cleanup still runs once (host review test R33).
- An unknown numeric application outcome also quarantines (R34).
- Extended SDK configuration prechecks cover CN override, event_handler,
  keep-alive and bounded timeout (R35).
- These are additional checks: they do not prove races between different
  FreeRTOS tasks. The single-owner and callback-quiescence constraints
  remain unverified in any real I/O context.
