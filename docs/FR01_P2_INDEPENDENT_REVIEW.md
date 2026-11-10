# FR-01/P2 — отдельный проход review ledger/drain

2026-11-02. Проверены `experiments/fr01/p2/ledger.{c,h}`, `drain.{c,h}` и
`tests/{LEDGER_ORACLE,DRAIN_ORACLE}.md`, `tests/test_{ledger,drain}.c`.
Это отдельный агентский проход после реализации другим агентом, а не независимый
внешний аудит и не доказательство аппаратных свойств ESP-IDF/Flash/FreeRTOS.

## Вывод

При заявленных предпосылках (один сериализованный owner, правильно
инициализированный объект, корректное monotonic time, достоверный backend ACK,
успешный completion только после действительного освобождения всех ресурсов)
в просмотренных путях не найден ложный permit, stale-ticket retirement новой
операции или обход cooldown. Эти предпосылки не реализованы адаптерами SDK.

Обнаруженный дефект сохранения BLOCKED до init исправлен владельцем кода и
повторно проверен этим проходом. Уточнены границы тестового покрытия и
предусловия zero initialization. Состояние исправлений фиксируется ниже.

## Замечания

| ID | Приоритет | Наблюдение | Статус |
|---|---|---|---|
| R1 | P2 | `d_error()` исходно менял только state. Последовательность zero object → d_error → d_init → d_open(true) снимала BLOCKED и открывала admission. Это особенно важно для ошибки bootstrap до обычного init | FIXED: d_error устанавливает initialized=true; независимый regression PASS после исходного RED |
| R2 | P2 | Надпись schedules=10000 представляла 10 000 повторений трёх порядков, а не 10 000 разных interleavings. Pthread stress первоначально проверял преимущественно bounded active и финальный drain, без внешнего accepted/completed accounting | Accounting FIXED: external accepted/retired и closed admission assertions; повторный ASan/UBSan/TSan PASS. Здесь явно указаны 3 разных порядка, не 10 000 уникальных interleavings |
| R3 | P3 | `d_init()` читает initialized и не обнуляет остальные поля; заголовок должен требовать заранее нулевой объект, как ledger.h. Передача неинициализированного stack объекта недопустима | FIXED: zero initialization явно указан в drain.h; текущие тесты соблюдали его и ранее |

P0/P1 в проверенном экспериментальном коде не выявлены. Это не исключает ошибок
за пределами покрытых условий и не разрешает интеграцию в production.

## Проверка контрактов

- **Ledger:** до STORE/ACK нет permit; backend error, readback mismatch, ACK
  на deadline/после него и regression clock оставляют sticky FAULT. Crash до ACK
  может оставить новый record, что согласуется с фактической ранней записью NVS.
- **Коррупция:** checksum ловит проверенные byte mutations; обе невалидные копии
  блокируют. Один валидный record допускается oracle, но может быть старым после
  повреждения нового. Защита частоты обеспечивается полной boot задержкой,
  не абсолютной сохранностью sequence или anti-rollback.
- **Replay:** старый корректный ledger принимается намеренно, предел показан
  тестом. Это нельзя назвать anti-rollback защитой.
- **Поколения drain:** unique epoch/serial/slot предотвращают retirement нового
  slot старым completion, включая reuse в той же epoch и после reopen.
- **Timeout:** deadline сравнивается по owner observation time; completion ровно
  на границе не освобождает разрешение и не снимает BLOCKED. Потерянный completion
  приводит к BLOCKED при следующем обработанном tick; tick не прерывает зависший
  owner или SDK call.
- **Cleanup:** после BLOCKED поздний успешный completion не возвращает DRAINED.
  Сохранённый active становится консервативным учётом неподтверждённых ресурсов;
  это не доказательство, что реальные ресурсы продолжают существовать или что
  они освобождены. Адаптер cleanup пока отсутствует.
- **Долгая недоступность AP:** 10 000 boot simulations проверяют продолжение
  выдачи разрешений после cooldown, несмотря на saturated failures=6. Каждый
  новый объект представляет предположенный реальный новый boot. Без reset и
  credential continuity adapters это не автоматическое восстановление устройства.

## Фактически выполненные проверки

1. `sh experiments/fr01/p2/tests/run.sh` — PASS исходного набора:
   ASan/UBSan ledger/drain, Clang Analyzer, 33 prefix cuts, 32 byte corruption
   mutations, 10 000 simulated boots, три повторяемых drain schedules и pthread.
2. Дополнительный отдельный review harness `/tmp/fr01-p2-review.jVITiA/review.c`:

   ```sh
   cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 \
     -fsanitize=address,undefined -fno-omit-frame-pointer \
     -I experiments/fr01/p2 experiments/fr01/p2/drain.c \
     experiments/fr01/p2/ledger.c /tmp/fr01-p2-review.jVITiA/review.c \
     -o /tmp/fr01-p2-review.jVITiA/review
   /tmp/fr01-p2-review.jVITiA/review
   ```

   PASS: 597 870 переходов — все prefixes девяти действий глубины 6 после init:
   open, admit, revoke, cancel, current/stale successful completion, error, tick,
   failed completion. Проверялись active == число live slots, active <= 8,
   sticky BLOCKED, DRAINED ⇒ active=0 и отсутствие admission вне OPEN.
   Это ограниченный перебор входных последовательностей, не exhaustive proof
   всех 64-bit значений, всех ticket histories или всех thread schedules.

   Дополнительно PASS: equal sequence/different record отклоняется; gap sequence
   отклоняется; обе ориентации adjacent records, идентичные copies, максимальный
   jitter и ACK за 1 ms до deadline принимаются по контракту.

   Воспроизведён R1: `PREINIT_ERROR_COUNTEREXAMPLE state_after_init=0 open=1`.
3. `P2_TSAN=1 sh experiments/fr01/p2/tests/run.sh` во время добавления regression
   владельцем — ожидаемый RED на `test_drain.c:11`, exit 134, до запуска TSan.
   Это подтверждает, что новый тест обнаруживал исходный R1; не выдаётся за
   TSan failure или успешную TSan проверку. Итоговый повтор фиксируется ниже.
4. После исправления: `P2_TSAN=1 sh experiments/fr01/p2/tests/run.sh` — PASS,
   exit 0: ASan/UBSan обоих модулей, Clang Analyzer, обновлённые pthread assertions
   и отдельный ThreadSanitizer run. Host TSan не доказывает FreeRTOS/SDK races.
5. Harness сохранён воспроизводимо в
   `experiments/fr01/p2/tests/independent_checks.c` и запускается отдельно:
   `sh experiments/fr01/p2/tests/run_independent.sh` — PASS, exit 0.
   Выполнены ASan/UBSan, 597 870 prefixes, ledger boundary cases и Clang Analyzer
   test source. R1 теперь проверяется assertion, не только печатью контрпримера:
   `PREINIT_ERROR_REGRESSION_PASS BLOCKED remains sticky`.
   Root runner этим review не изменялся.

## Границы доверия и оставшиеся блокеры

- Контракт backend_ok/readback ещё не имеет NVS adapter. Модельный memcpy не
  доказывает атомарность физической Flash при brownout.
- Контракт completion.success ещё не имеет TCP/TLS/RPC adapter и cancellation
  proof. Изменение Boolean не останавливает сетевую операцию.
- Нет доказанного bounded пути esp_restart: shutdown handlers остаются блокером,
  описанным в `FR01_P2_SDK_STORAGE_RESTART.md`.
- Единство ledger reservation, drain completion и reset intent ещё требует
  композиционного coordinator/adapter test; отдельные PASS модулей его не заменяют.
- В модели отсутствует источник NETWORK_VALIDATED и event correlation; proof=true
  — внешнее допущение. Production/diagnostic gate этим кодом не открывается.
- Произвольная порча RAM объектов, forged backend success, неверное переданное
  время и уничтожение/re-init owner посреди boot не покрываются. Caller contract
  обязан предотвращать эти действия; hostile RAM attacker требует другой модели.
- Аппаратные HIL, реальные credentials, сетевые операции, Flash/NVS/eFuse writes,
  provisioning и устройство не использовались этим review.
