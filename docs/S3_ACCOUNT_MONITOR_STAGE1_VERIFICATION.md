# S3-M1 — результаты реализации контроллера account alerts

Дата: 2026-11-03.
Ветка: `lab/s3-account-alert-transaction`.
ТЗ/независимый oracle: `642872c`; код и тесты: `8f08b7d`.

## Область реализации

Добавлен `firmware/esp32s3/main/s3_account_monitor.{c,h}`,
компонент C11 без ESP-IDF runtime I/O, секретов, NVS или sockets.
`firmware/esp32s3/main/CMakeLists.txt` добавляет C файл в
ESP-IDF компонент. Исходный `app_main` диагностики PSRAM
**не изменён** и не запускает мониторинг.

Функции компонента: approve_baseline (только после внешнего
явного одобрения и полного валидного снимка), observe,
peek pending account alert, ack(token, success).
Обнаруживаются ADDED, REMOVED, CHANGED (имя/группа).
При неуспешной доставке, неверном/старом token либо следующем
снимке во время pending baseline не продвигается.
Baseline фиксируется только после ACK всех событий.

**Важно:** `delivered=true` должен подаваться из будущего
проверенного HTTPS Bot API sender только при успешном
ответе Telegram (HTTP 200 + JSON `ok=true`).
Это не доказательство прочтения сообщения пользователем.
В текущем коде нет такого sender и нет реального HTTPS I/O.

## Выполненные проверки

| Проверка | Результат |
|---|---|
| `sh firmware/esp32s3/tests/host/run_account_monitor.sh` | PASS |
| Неверные/неполные снимки, дубликаты, out-of-bound, NUL | PASS (host) |
| Обнаружение add/remove/change, неверный/false/stale ACK | PASS (host) |
| Отказ переписать pending; baseline commit после последнего ACK | PASS (host) |
| До 128 событий на полном замещении 64 имён | PASS (host) |
| Exhausted token -> sticky fail closed | PASS (host) |
| Independent matrix: 1024 вариантов, 2432 событий | PASS (host) |
| Host `-fsanitize=address,undefined` | PASS |
| Clang static analyzer `--analyze` | PASS |
| ESP-IDF v5.5.6 S3 `idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | PASS, .bin 204720 bytes |
| S3/FR01 existing regression runners | 11 PASS, 0 FAIL |
| `git diff --check`; отсутствие C3 изменений | PASS |
| Physical ESP32-S3, Wi-Fi, Dahua, Telegram | NOT RUN |
| Persistent delivery/baseline across reboot | NOT IMPLEMENTED |

Компонент хранит до двух `users_snapshot_t` и до
`2*DAHUA_MAX_USERS` alert events в фиксированной RAM;
это значительно больше одной FreeRTOS task stack.
Размещать в статической памяти, не в автоматическом стеке.

## Отдельный технический/security review

**P0 / release blocker:** `dahua_snapshot_parse()` устанавливает
`validated_complete=0` в любом успешном пути.
Поэтому компонент **обязан отказывать** реальному parsed snapshot
до внешнего доказательства полноты. Установка флага вручную
в производственном коде была бы подменой security proof.
В тесте `validated_complete=1` является только oracle-fixture.

**P0 / release blocker:** `owner_approved=true` — аргумент
функции, а не удостоверение пользователя. Реальное начальное
одобрение требует secure owner authentication / provisioning.
Нельзя выдавать это за готовый allowlist. Текущая
`approve_baseline` фиксирует наблюдаемый список, а не
безусловное разрешение для аккаунтов.

**P1 / reliability:** компонент RAM-only. Перезагрузка
теряет pending alerts и baseline. Пока не реализован
износостойкий журнал/queue + power-cut восстановление,
нельзя обещать отсутствие потерь при отключении питания.
Встроенная C3 не изменена; утверждать, что её баг исправлен,
нельзя.

**P1 / availability:** пока pending не подтверждён, новые
snapshots возвращают BUSY, а временно появившийся и
исчезнувший между снятиями аккаунт может быть пропущен.
Нужен durable bounded outbox независимо от новых снимков,
ограниченный polling и escalation при длительной недоставке.

**P1 / trust:** ACK от внешнего отправителя может быть ложным
при ошибочной интеграции. Нужен HTTPS CA+hostname, строгий
ответ Bot API, дедупликация и bounded retries. Не считать
HTTP 200 достаточным без проверки `ok=true`.

**P2 / concurrency:** только один владелец owner task.
В API нет блокировок для вызова из нескольких FreeRTOS задач;
внешняя интеграция должна обеспечивать сериализацию.
В противном случае возможны гонки.

**P2 / payload:** Dahua Group строка допускает байты
выше ASCII, поскольку существующий parser принимает их.
Перед формированием Telegram JSON нужна отдельная
валидация UTF-8 и безопасная сериализация данных.

**P2 / proof:** результат internal `APP BUILD PASS`
не доказывает никакую передачу по Wi-Fi, получение списка
пользователей или Telegram notification.

## Следующий этап

S3-M2: интеграция защищённой конфигурации и подтверждение
реального Dahua HTTPS/HTTP API на конкретной модели;
реальный sender Telegram HTTPS/JSON и устойчивый
outbox с ACK semantics. Только после прохождения
negative tests и работы на S3 можно включать runtime
без изменения существующей C3.
