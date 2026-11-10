# S3-N2B2 — независимый host oracle до реализации

Дата: 2026-11-03. Статус: **TEST DEFINITION, НЕ результаты**.
Расширение 32 N2-сценариев из `S3_N1B2_N2B2_TEST_ORACLE.md`.

| ID | Сценарий | Ожидаемый результат |
| --- | --- | --- |
| C01 | Published BoringSSL/NIST AES-256-GCM zero key/IV/plaintext | ciphertext cea7403d4d606b6e074ec5d3baf39d18, tag d0d1c8a799996bf0265b98b5d48ab919; decrypt exact |
| C02 | C01, изменённый tag или ciphertext | AUTH_FAIL, output wiped |
| C03 | Checkpoint N2B1 canonical pending state, generation G | Authenticate and decode in scratch only; no live publish |
| C04 | Любой authenticated header byte (slot/key/ID/epoch/gen/kind/nonce/length/version) изменён | Reject: invalid fields OR GCM AUTH_FAIL |
| C05 | Record/marker ciphertext или tag изменён | BLOCKED; no ACK |
| C06 | Zero/missing/oversize length, truncated record, excess bytes | BLOCKED; no out-of-bounds |
| C07 | Wrong device/owner/key/epoch/slot binding | BLOCKED; no publish |
| C08 | reserve_nonce failure, duplicate fake nonce, counter exhaustion | BLOCKED, no write; no nonce reuse |
| C09 | generation 0/MAX/next overflow | BLOCKED |
| C10 | initial trusted_floor=0 + two empty slots | EMPTY_MODEL only with externally asserted fresh trust fixture |
| C11 | committed G, next PREPARED G+1, power cut before marker | Recover committed G |
| C12 | prepared write physically applied then returns error | AMBIGUOUS/BLOCKED, no blind retry |
| C13 | record readback corrupt or missing | BLOCKED |
| C14 | marker write after persistence returns error | BLOCKED; current state not published |
| C15 | marker readback missing/corrupt/torn | BLOCKED |
| C16 | marker committed but trusted floor not updated | BLOCKED at recovery; do not choose arbitrary older state |
| C17 | trusted floor advanced but caller got error | Live unchanged; on recovery recover G+1 if record+marker authenticated and matching floor |
| C18 | floor claims G+1 but record/marker absent | BLOCKED |
| C19 | duplicate committed generations or gap | BLOCKED |
| C20 | old authenticated Flash snapshot with newer floor | BLOCKED |
| C21 | old Flash snapshot with rolled-back FAKE floor | Cannot claim anti-rollback protection; explicitly document |
| C22 | missing/invalid provider, lack of identity proof | BLOCKED; no production admission |
| C23 | error injection after each T0-T7 transition | No false positive commit or ACK |
| C24 | deterministic 10 000 structural mutations | No sanitizer/UB/stack overflow |
| C25 | missing retry ledger/reboot | Production remains BLOCKED regardless of host test results |

Nonce producer and trusted floor are **test fakes**. Это ни в коем
случае не security/physical HIL oracle. На практике ошибки C16/17
означают возможную потерю доступности, требующую owner-authorized
восстановления, а не автоматический reset.
