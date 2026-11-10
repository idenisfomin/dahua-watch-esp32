# NP-02 — Host-only executor evidence verification and security review

Дата: 2026-11-05. Режим: только локальные тесты Mac и диагностическая сборка без прошивки.

## Исходная точка

- Ветка: `lab/np02-host-executor-evidence-20261105`, создана из чистого NP-01 HEAD `54de687`.
- ТЗ и независимый oracle: `592b7e5` (коммит до реализации).
- Host-only модель и тесты: `532c058`; усиление по результатам security review: `3dad5eb`.
- ESP-IDF v5.5.6, локальная установка `~/esp/esp-idf-v5.5.6`, SHA начинается с `880a203a`.
- Оригинальные S3 HTTPS адаптеры, `app_main`, `sdkconfig`, C3, устройства, секреты и Dahua **не изменялись**.

## Зависимости и выводы по ESP-IDF

Проверены локальные исходники SDK:
- `components/esp_http_client/include/esp_http_client.h:357-366`: `esp_http_client_cancel_request` закрывает текущий сокет и **открывает новый** в том же контексте. Это НЕ барьер завершения.
- `components/esp_http_client/esp_http_client.c:437-458`: подтверждена реализация cancel/reconnect.
- `esp_http_client.c:1879-1887`: `esp_http_client_close` отправляет `HTTP_EVENT_DISCONNECTED`, сбрасывает состояние и возвращает результат `esp_transport_close`; успешный HTTP-ответ не является доказательством завершения этого вызова.
- `esp_http_client.c:1044-1084`: `esp_http_client_cleanup` вызывает `esp_http_client_close`, **игнорирует возвращаемое значение** и для ненулевого handle доходит до `return ESP_OK`. Следовательно, `cleanup == ESP_OK` сам по себе **не доказывает** успешного закрытия соединения. Нельзя повторять cleanup на уже освобождённом handle.
- Существующие `firmware/esp32s3/main/dahua_rpc2_https.c` и `s3_telegram_https.c` игнорируют коды close/cleanup. NP-02 их намеренно не меняет: невозможно доказать допустимость асинхронного закрытия чужого handle без определённого owner/worker контракта.

Официальный API: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html

## Реализация

Файлы: `experiments/np02/SPEC.md`, `executor_evidence.[ch]`,
`tests/ORACLE.md`, `tests/test_executor_evidence.c`, `tests/run.sh`.

`np02_gate` связывает максимум восемь tickets NP-01 с последовательными синтетическими этапами:
`IO_RETURN -> CLOSE_OK -> CLEANUP_OK -> WORKER_EXITED -> CALLBACKS_QUIESCED`.
Пока все пять этапов не получены в правильном порядке, `np02_publish`
возвращает WAIT и не передаёт `retired=true` в NP-01.
В DRAINING финальный результат удаляется как stale; новый epoch может открыться
лишь после освобождения всех NP-01 операций.
Любой провал этапа, неточный ticket, нарушение последовательности,
отказ cancel, ambiguous outcome или deadline блокирует повторный вход
через QUARANTINED (stale callback игнорируется, не удаляет чужой slot).

**Security review дополнение:** событие переполнения очереди может потерять
сам ticket; per-ticket fail API не способен корректно обработать эту ситуацию.
Добавлен только модельный `np02_global_fault()` + тесты S33–S35.
Реальная task/ISR-safe sticky overflow регистрация НЕ реализована.

## Реально выполненные проверки

| Проверка | Команда / факт | Результат |
| --- | --- | --- |
| NP-02 host | `sh experiments/np02/tests/run.sh` | E01–E32, S33–S35: PASS (35 проверок), exit 0 |
| Host sanitizer | тот же runner, clang ASan/UBSan | PASS; зафиксированных ошибок нет |
| Clang static + banned symbols | E32, `clang --analyze`, `nm -u` | PASS, нет SDK/network/heap/FreeRTOS символов NP-02 |
| Target compile | `xtensa-esp-elf-gcc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -c experiments/np02/executor_evidence.c` | PASS после review, compile-only |
| NP-01 regression | `sh experiments/np01/tests/run.sh` | PASS |
| TGCM regression | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | 212 tests, OK, exit 0 |
| S3 host regression | `python3 tools/s3_autopilot.py --skip-build` | 30/30 PASS, exit 0 до review и 30/30 PASS, exit 0 после review |
| Диагностическая сборка (первый запуск) | `idf.py -DIDF_TARGET=esp32s3 build size` одновременно с autopilot | FAIL: CMake не нашёл `build_properties.temp.cmake`. Причина не доказана; **не скрывать сбой** |
| Диагностическая сборка (повтор) | `idf.py -DIDF_TARGET=esp32s3 reconfigure build size` после окончания autopilot | PASS, exit 0; `idf.py size` 204601 байт, DIRAM 59843 |
| Git | `git diff --check`, `git status --porcelain` | Запланирована финальная проверка после commit |

Autopilot reports: `build/s3-autopilot/report-20261105T193445Z-24251.json` (до review), `build/s3-autopilot/report-20261105T193827Z-27359.json` (после review). Оба в игнорируемом Git каталоге build.

Первая параллельная ошибка CMake исчезла при последовательной сборке; совместный запуск регрессионных скриптов и `idf.py` против одного каталога сборки может быть возможной причиной, но **это не подтверждено независимо**. Не выполнялись `fullclean`, `flash`, `erase_flash` или работа с eFuse.

Собран **существующий диагностический S3 образ**; NP-02 не включён в `app_main` и не проверен end-to-end на аппаратуре.

## Security review: ограничения и блокеры

1. **Нет реальных свидетелей:** каждый `passed=true` — host-ввод. Он не доказывает закрытие сокета, TLS/HTTP cleanup, завершение задачи или отсутствие callback.
2. **Нет атомарности между Wi-Fi событием и admission:** все API предполагают одну сериализованную task; параллельный producer должен передавать события через очередь с sticky overflow. Это не реализовано.
3. **Нет подтверждённого владельца HTTP handle:** нельзя безопасно закрывать/cleanup handle из другой task во время блокирующего I/O без исследования конкретного SDK и отдельного эксперимента.
4. **Нет гарантии своевременной отмены:** у модели нет часов/таймеров; `np02_deadline` должен вызываться внешним owner. Unresponsive task остаётся карантинным риском.
5. **NP-01 остаётся вызываемым напрямую:** внешний код способен вызвать `tp_finish(...,true)` в обход NP-02. При будущем подключении нужно закрыть этот обход архитектурно (private/opaque owner API, единая admission/finish граница).
6. **Нет защиты после reset:** epoch, ticket и карантин RAM-only. Power-loss, reboot, durable idempotency и replay не реализованы.
7. **Нельзя подтвердить отсутствие внешнего эффекта по HTTP timeout:** неизвестный исход требует AMBIGUOUS и запрета автоматического retry; особенно для Dahua и Telegram.
8. **Нет production-security доказательств:** TLS chain/hostname, network binding, NVS/Flash encryption, anti-rollback, crash/recovery, heap/stack under load не проверялись.

## Итог

- NP-02 synthetic host evidence gate: **HOST VERIFIED** в пределах oracle и проверок.
- ESP32-S3 real TCP/TLS/HTTP transport: **NOT VERIFIED**.
- HIL: **NOT RUN**.
- Real Dahua / Telegram network: **NOT RUN**.
- Auto-delete / production: **BLOCKED**.

Следующий отдельный безопасный этап (NP-03): контракт сериализованного SDK executor/worker и fault-injected SDK mocks с отдельным подтверждением lifetime handle, ещё без интеграции в рабочую прошивку; затем HIL только по отдельному согласованному плану.
