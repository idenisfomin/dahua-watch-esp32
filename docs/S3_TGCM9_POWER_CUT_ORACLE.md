# TGCM9 — power-cut/recovery fault model (ТЗ + oracle до кода)

Дата: 2026-11-05. Вход TGCM7/8 + TGCM4 recovery model. Статус: **host-only simulation**.

## Техническая задача
Написать полностью детерминированную модель возможной транзакции защищённого состояния (pause/owner/cursor) с синтетическим внешним floor, фиксированным событием отключения питания после каждого шага и независимым oracle восстановления. НЕ имитировать, будто NVS/crypto/secure element уже существует.

## Предлагаемые состояния (не firmware wire ABI)
- COMMITTED(N) + FLOOR(N), STOPPED.
- STOP_DRAIN -> PREPARE(N+1) -> DURABLE_READBACK -> FLOOR_ADVANCE -> FINALIZE(N+1) -> REOPEN_COMPARE.
- Возможные отказы: power-cut на каждой границе; неатомарная запись; подмена auth, non-durable pause; floor jumps >1; счётчик исчерпан/недоступен; replay старого аутентичного снимка.
- Любой несинхронный/неподтверждённый результат должен оставить `STOPPED`, `NO_POLL`, `NO_DELETE`, `NO_ACK`.
- Даже оба числа совпали после полного replay -> результат `MODEL_MATCH` (уязвимость при компрометации floor) и продолжение STOPPED. Нельзя трактовать модельное совпадение как permission.
- Если power-cut до floor advancement, подготовленная запись не считается подтверждённой; система не «догоняет» floor. Если floor опередил state, авторемонт запрещён.
- Контроль counter read/update должен учитывать возможность skipping на power loss (подтверждено для ATECC608B-TNGTLS); совпадение +1 не гарантируется.
- Конкретные Flash offsets и destructive tests не создавать, не обращаться к реальной плате.

## Oracle TGCM9
| ID | Инъекция | Expected recovery |
|---|---|---|
| P9-01 | cold boot baseline N==floor | MODEL_MATCH, STOPPED |
| P9-02 | cut до stop/drain | STOPPED, release BLOCKED |
| P9-03 | cut после PREPARE до floor | PENDING_UNRESOLVED, STOPPED |
| P9-04 | cut после FLOOR_ADVANCE до FINALIZE | ROLLBACK_DETECTED_MODEL, STOPPED |
| P9-05 | cut после FINALIZE/REOPEN | MODEL_MATCH, still STOPPED |
| P9-06 | counter increments by 2 | FLOOR_DIVERGENCE, STOPPED |
| P9-07 | stale authenticated Flash snapshot | ROLLBACK_DETECTED_MODEL, STOPPED |
| P9-08 | replay snapshot + floor | MODEL_MATCH, still STOPPED (known limitation) |
| P9-09 | corrupt snapshot/auth or missing floor | FAIL_CLOSED, STOPPED |
| P9-10 | all combinations cut points, extra increments, auth states | ALWAYS STOPPED, NO_DELETE/ACK |
| P9-11 | numeric overflow/underflow/boolean-as-int | INVALID_INPUT, STOPPED |
| P9-12 | production admission request | BLOCKED; no code path to enable |

## Приёмка
Детерминированные tests, таблица fault matrix и отдельно указанные пределы моделирования. Никакой HIL/power switching не выполняется, успешный build не даёт HIL PASS. Остальные 103 host tests TGCM5/TGCM6/autopilot остаются PASS.
