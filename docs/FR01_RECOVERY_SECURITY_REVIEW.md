# FR-01 — отдельный code/security review

2026-11-02. Отдельный проход после реализации/тестов тем же Codex; не внешний
независимый аудит. Рассмотрены policy API, bounds, mock oracle, actual-controller
counterexample, SDK references и тройная build isolation.

## Findings

| Приоритет | Наблюдение | Решение / статус |
|---|---|---|
|P1 blocker|Public GOT не содержит attempt; phase/ACK/snapshot принимает delayed old event во второй попытке|Контрпример настоящего controller PASS; production gate открывать нельзя|
|P1 blocker|esp_restart вызывает shutdown handlers до noos WDT; Wi-Fi stop/owner I/O могут зависнуть|Reset adapter не включён; требуется bounded shutdown/watchdog доказательство и HIL|
|P1 blocker|RAM-only credentials после reset отсутствуют; trusted ledger/persist ACK — пока внешние предпосылки|Никакой NVS записи/фиктивного persistence; интеграция BLOCKED|
|P1 blocker|Нет доказанного concurrent gate/cancel всех настоящих TCP/TLS/RPC sessions|Новый policy не имеет open API; existing gate CLOSED, transport не менялся|
|P2|RTC_NOINIT не crash-safe storage; corrupt/rolled-back ledger может нарушить retry budget|Untrusted/out-of-range запрещены; rollback корректного старого ledger не детектируется модулем, обязанность backend|
|P2|Reboot теряет volatile monitoring/outbox; конечный budget прекращает recovery даже если AP позже вернулась|Явно описанная потеря liveness, требуется продуктовая политика refill/reconciliation|
|P2|Скрытый event post failure остаётся только SDK log; snapshots имеют TOCTOU|Не обещается немедленное обнаружение loss или полное покрытие ошибок SDK|
|P2|Существующий HTTPS adapter игнорирует return close/cleanup и не имеет cancellation hook|Зафиксировано, без production правок; нужно отдельное обоснование и integration tests|
|P3|Jitter modulo имеет смещение; sample пока внешний deterministic input|Граница задержки проверена; не криптографическая RNG/не гарантия распределения флота|
|P3|Симулированный новый policy object не равен hardware reboot|Разделены статусы, реальный reset NOT RUN|

P0 в офлайн изменениях не обнаружено. Findings P1 выше блокируют FR-01,
а не означают новую включённую уязвимость: ни один runtime controller не изменён.

## Проверенный код

- budget проверяется до shift/add, максимальный consumed6; никаких переполнений
  retry counter. Единственное продвижение consumed — request reserve+1.
- Deadline сложение проверяется до выполнения; clock назад terminal offline.
  Timeout имеет приоритет над поздним persist/drain ACK. SDK event ACK отдельно.
- INIT повтор запрещён; вызов step до init также блокирует повторный init.
- Loss очищает наблюдаемые flags; дубликат не продлевает drain deadline.
- Auth/intentional stop/API/critical error не создают бесконечный reboot loop.
  REBOOT intent однократный; его исполнение отсутствует.
- Нет pointer на SDK payload/netif, malloc/free, новых queues/tasks и доступа
  callback к policy. Single owner — явное требование, не скрытая thread safety.
- Фикстуры синтетические; parser/credentials storage не меняются. Новый журнал
  сообщает только state/константы, не сырой сетевой payload.
- Counterexample включает реальный controller TU; stubs и прежние49 tests не
  корректировались для PASS. Oracle commit предшествует implementation commit.
- Новый target имеет собственный app_main и CMake; existing graph/ELF не содержат
  fr01_policy symbols. Единственная compile-интеграция — experiments/fr01/idf.

ASan/UBSan/Clang policy PASS; existing pthread controller/gate TSan PASS. Никакой
из этих результатов не доказывает FreeRTOS scheduling, driver reset, NVS atomicity
или восстановление AP. Намеренно отсутствует успешный NETWORK_VALIDATED path:
это честный blocker, а не «идеальная safety» готового reconnect.

Для принятия варианта C нужны как минимум проверенный backend с anti-rollback
семантикой бюджета, credentials continuity, bounded stop/reset/drain, конкретный
transport protocol и validation proof. Для A/B нужен поддержанный источник
корреляции или полный producer barrier. Возможное SDK instrumentation — только
в отдельной копии; установленный SDK не изменён.
