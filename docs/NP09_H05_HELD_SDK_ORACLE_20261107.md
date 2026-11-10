# NP-09/H05 — независимый oracle для STOP при удерживаемой SDK producer lease

Дата: 2026-11-07. Лабораторная ветка
`lab/np09-h05-held-sdk-20261107`; база `7136f87` clean.
Стандарт: ESP-IDF 5.5.6, SDK commit
`880a203ae603d08a94d06aa01e0d6761958e5e9e`.

## Подтверждённое исходное состояние

NP08 `np08_sdk_post_bounded` получает producer lease до чтения
SDK handle и освобождает её **после возврата**
`esp_event_post_to`. `np08_sdk_stop` записывает STOP bit,
`np08_sdk_teardown` проверяет `np08_owner_can_unregister`.
Если lease_count>0, ожидается `NP08_WAIT` и никакого вызова
SDK unregister/delete. Уже есть host-модели NP08 R41/R44/R50;
они не аппаратные гарантии.

## Цель и границы

H05 проверяет гарантированное отсутствие преждевременного
unregister/delete, **пока отдельный producer находится в
SDK-вызове и сохраняет lease**, в сценарии STOP владельцем
во время этой операции.

**Host oracle** использует управляемую остановку внутри
fake `esp_event_post_to` и атомарные READY/ENTERED/RELEASE
события. Действительный ESP-IDF SDK аналогичного управляемого
barrier не предоставляет. Отдельная физическая проверка
`NP08_WAIT` без подтверждения входа именно в
`esp_event_post_to` будет считаться **HIL INCONCLUSIVE**,
а не H05 HIL PASS.

H05 не разрешает real TCP/TLS, повтор запросов,
автоматическое удаление аккаунтов Dahua, изменение NVS,
eFuse, OTA или сетевой трафик. Никакой production-код
не подключается.

## Предопределённые критерии H05-01..H05-18

| ID | Условие | Независимое ожидание |
| --- | --- | --- |
| 01 | Setup owner, worker, custom loop | INIT/REGISTERED, очередь ограничена |
| 02 | Producer вызвал bounded SDK post | Fake SDK сообщает ENTERED; lease_count строго 1 |
| 03 | Owner вызывает PARK+STOP при ENTERED | STOP OK, новая post запрещена |
| 04 | Owner вызывает teardown при held lease | строго NP08_WAIT; unregister/delete SDK counters=0 |
| 05 | Повторная teardown до RELEASE | NP08_WAIT, unregister/delete=0 |
| 06 | RELEASE успешного SDK post | SDK возвращает ESP_OK; producer освобождает lease |
| 07 | Owner получил completion (pthread_join) | lease_count=0; строго NP08_RETIRED; SDK unregister/delete=1/1 |
| 08 | SDK post вернул ошибку при RELEASE | NP08_QUARANTINED; NP08_FAILED; SDK unregister/delete остаются 0 |
| 09 | Owner после ошибочного post пытается teardown | NP08_QUARANTINED; не ретировать |
| 10 | ENTERED deadline exceeded, producer не вошёл | FAIL CLOSED; не unregister/delete; управляемая очистка только host тестового harness |
| 11 | RELEASE deadline exceeded | FAIL CLOSED; не unregister/delete пока lease активна; после controlled test release + join проверять журнал, но не выдавать нормальный PASS |
| 12 | После STOP новая bounded post | NP08_BLOCKED без второго SDK call |
| 13 | Некорректный wait_ticks (>10) | NP08_INVALID без lease/SDK post |
| 14 | Очередь/SDK failure опубликована до освобождения lease | Любая ошибка SDK не позволяет RETIRED даже когда lease_count уже ноль |
| 15 | Успех/неуспех повторяется многократно | Нет утечки thread context или ложной ретирации в рамках host |
| 16 | Sanitizers, Clang analyzer, unchanged NP08 tests | PASS, старые тесты не переписаны |
| 17 | ESP-IDF SDK compile/link | Не равно HIL; если нет instrumented реального SDK entered proof — HIL NOT VERIFIED |
| 18 | HIL gate/restore | Перед любой записью свежая board identity/backup/geometry/hash, только app 0x10000, обязательный rollback. Никакой аппаратной записи до независимого подтверждения механизма ENTERED |

## Состояния и обработка ошибки

READY → PRODUCER_ENTERED_SDK (lease=1) → OWNER_STOP
→ STOPPED_WAIT_LEASE → RELEASE_SUCCESS → ACK/JOIN →
UNREGISTERED → RETIRED.

При SDK error:
READY → PRODUCER_ENTERED_SDK → STOPPED_WAIT_LEASE
→ RELEASE_FAILURE → QUARANTINED. **Не** вызывать unregister/delete.

При timeout:
WAIT_ENTERED/WAIT_RELEASE → FAIL_CLOSED;
boot-lifetime контекст сохраняется. На host допускается
освобождение тестового barrier и join для устранения thread
leak после фиксации отказа. Это **не** production recovery.

Новый H05 тест не модифицирует старый NP08 test oracle:
переиспользует реальный `np08_sdk_post_bounded` и C11 модель.
Негативный контроль обязан обнаруживать намеренное нарушение
(например, разрешение unregister при lease_count=1),
не ослабляя ожидаемые результаты.

## Критерии завершения этапа

1. Commit oracle **до** новой H05 реализации.
2. Отдельный H05 host test с реальным pthread, barrier внутри SDK mock;
   сценарии SUCCESS, SDK_FAILURE, TIMEOUT, BLOCKED_AFTER_STOP.
3. ASan/UBSan, Clang Analyzer, NP08/NP09 H02/H03/H04 regression;
   если нужен новый production SDK API — только после проверки
   фактической документации и совместимости.
4. Документировать результаты, файл diff, ошибки, ограничения.
   **HOST PASS не равен HIL PASS**.
5. Не прошивать H05 лишь ради отметки PASS: настоящий HIL
   требует контролируемого SDK-entered witness и независимой
   аппаратной проверки release условий.

Production остаётся **BLOCKED** вне зависимости от host PASS H05.
