# S3-N2A — offline checkpoint coordinator, результаты и review

Дата: 2026-11-03. Ветка lab/s3-n1-provisioning-model.
ТЗ и oracle предварительно сохранены коммитом 6afc9c4.

## Реализация (вне production runtime)

- `firmware/esp32s3/main/s3_n2_checkpoint.{c,h}`:
  синхронный single-owner транзакционный coordinator поверх
  существующего M1; не создаёт вторую очередь.
- Инициализация требует выделенную отдельную
  `s3_account_monitor_t scratch` и сохранённую модельную
  sequence. `live` и `scratch` **не могут совпадать**.
  Размещать статически, вне FreeRTOS task stack.
- Approve, observe и verified ACK применяются сначала к
  scratch, затем вызывается внешняя `persist()`; только
  при `true` публикуется новое live состояние.
- При неуспехе persist: `STORE_AMBIGUOUS` и липкий
  `blocked=true`, live не изменяется. Требуется verified
  store recovery; retry вслепую запрещён.
- Перед восстановлением shape-check ограничивает pending
  до 128, количество аккаунтов до 64, NUL-терминацию
  имён/групп, monotonic event tokens и курсор.
- Нет NVS / durable Flash journal / serialization /
  cryptographic MAC / anti-rollback / sync fsync/commit.
  `persist` в тестах только memory mock.
- Объект N2 включён в CMake для compile-only проверки;
  `app_main` неизменён, N2 не вызывается из runtime.
- M2B-1 пока вызывает M1 ACK напрямую; нельзя активировать
  production pipeline до интеграции с этим coordinator
  И до настоящего безопасного persistent backend.

## Фактические тесты на Mac

| Проверка | Результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_n2_checkpoint.sh` | PASS |
| Initial approve: no completeness / no owner | PASS reject |
| Mock store success/failure: no premature publish | PASS |
| Observe new guest, false/out-of-order ACK | PASS |
| Two alerts with final baseline commit only after ACKs | PASS |
| Mock restore from saved state after simulated restart | PASS model |
| Ambiguous commit (mock store written, receipt lost) | PASS blocked until recovery |
| Corrupt pending count, token, cursor, snapshot count | PASS reject |
| UINT64 sequence overflow | PASS fail closed |
| ASan / UBSan / Clang analyzer | PASS |
| ESP-IDF v5.5.6 S3 build/size | PASS |
| Полные host regressions S3/FR01 | 19 PASS, 0 FAIL |
| Physical reset/power cut/encrypted NVS recovery | NOT RUN |
| Real SDK NVS atomicity / tamper / anti-rollback | NOT IMPLEMENTED |

## Отдельный security/reliability self-review

**P0:** Memory mock `persist=true` не доказывает durable
store. Production adapter должен быть атомарным, версионированным,
защищённым от подмены/отката, шифрованным и протестированным
на реальном flash. NVS multi-key atomics не предполагаются.

**P0:** Нынешние M2B retry/ACK используются вне N2.
Прямой вызов M1 ACK всё ещё может продвинуть RAM baseline
без сохранения. Запрещено объявлять end-to-end мониторинг
или outbox durable до полной интеграции owner path.

**P1:** Входная `trusted_recovered_sequence` — доверенный
параметр, его аутентичность и монотонность вне компонента.
Shape-check обнаруживает ошибки индексов, но не криптографическое
вмешательство и не корректность всех смысловых полей.

**P1:** Слишком частые storage transactions (включая ACK
на каждое событие) могут изнашивать Flash. Нужен wear
budget и measured write profile до выбора backend.

**P1:** Power cut после принятия сообщения Telegram,
но до authenticated persistent ACK может вызвать дубль.
Exactly-once сообщения не поддерживаются Telegram Bot API.

**P2:** Полное копирование `s3_account_monitor_t` расходует
значительный static RAM. Реальный internal heap/TLS peak
на S3 необходимо измерять и не подменять объёмом PSRAM.

**P2:** Компонент single-owner, persist callback синхронный,
не может безопасно использоваться внутри event callback.
Сериализация account names и миграции схемы еще не реализованы.

Этот обзор является self-review, не внешней проверкой.
Status: N2A HOST+BUILD PASS, N2 durable/production BLOCKED.
