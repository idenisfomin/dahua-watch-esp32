# TGCM4 — независимые сценарии до реализации
Ожидаемые результаты основаны на PRD FR-08/09/12, fail-closed и Bot API,
а не на успешном выполнении прежних mocks. Все данные синтетические.

| ID | Сценарий | Ожидание |
|---|---|---|
| A01 | Доверенный challenge + правильный HMAC | одноразовое принятие |
| A02 | Любое поле transcript/tag изменено | reject |
| A03 | Replay после успеха/cancel/expiry | reject |
| A04 | 3 неверных proof | closed, новое proof reject |
| A05 | Нет physical admission, нулевой nonce/ID/gen, bad time | reject |
| A06 | Clock rollback, deadline overflow, crypto failure | closed |
| A07 | Physical revoke после challenge | closed |
| B01 | Kconfig OFF | zero NVS read/write, output zero |
| B02 | Runtime SB/FE/release/partition отсутствует | zero NVS IO |
| B03 | Flags ON, secure store не подготовлен | zero NVS IO |
| B04 | Pause отсутствует | boot BLOCKED, stopped default |
| B05 | Pause owner/gen mismatch, corrupt size/schema | BLOCKED |
| B06 | Pause twice | одно сохранение, повтор idempotent |
| B07 | set/commit/readback fail, write-before-error | no success |
| C01 | Owner+cursor+pause exact match | load token and cursor |
| C02 | Power cut до owner | BLOCKED |
| C03 | Owner записан, cursor отсутствует | BLOCKED, no auto repair |
| C04 | Cursor записан, pause отсутствует | BLOCKED |
| C05 | Owner/gen mismatch или cursor < initial | BLOCKED |
| C06 | Любой corrupt/read error | output wiped, no write |
| C07 | Simulated process restart | persisted pause retained |
| D01 | Hardware gate revoked после prepare | no fetch/send/pause/commit |
| D02 | Wi-Fi loss / epoch changed during fetch/send | старый result rejected |
| D03 | Неоднозначный sendMessage | cursor unchanged; reply may duplicate |
| D04 | cursor write failure | sticky fault; no next offset |
| D05 | /pause persistence fails | no success reply, no cursor advance |
| D06 | Repeated update | no repeated dangerous effect |
| E01 | ASan/UBSan, static analyzer, all offline regression | no findings/failures |
| E02 | IDF objects+build/size, main unchanged | compile-only PASS |
| H01 | Physical button, key protection, power cut, TLS/network heap | NOT RUN |
