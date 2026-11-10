# S3-TGCM1 — Telegram-команды Dahua Guard: offline verification

Дата: 2026-11-04. Ветка `lab/s3-telegram-commands-20261104`.
Начало: git clean, HEAD `92757bc`; doc-first ТЗ `cb5dfc0`.

## Реализованные интерфейсы

- `s3_tg_commands.[ch]`: strict bounded `getUpdates` JSON decoder.
  Только `from.id == configured owner_user_id`,
  `chat.id == configured owner_private_chat_id`,
  `chat.type == private`, `from.is_bot=false`.
  Ignore без ответа для посторонних и медиа. Только точные команды,
  подтверждение синтаксиса, проверка уникальных ключей, update-id,
  JSON trailing junk, NUL, дубликатов, порядка/размера.
- `s3_tg_updates_https.[ch]`: ограниченный compile-only outbound
  GET `api.telegram.org:443` (`getUpdates`), сертификат + hostname
  через CRT bundle, no HTTP fallback, proxy или redirects; максимум
  4 события и 8192 байт, 5s I/O и 12s общий deadline,
  без повторов. Нет вызова из `app_main`.
  Токен в URI только по контракту Telegram; debug/verbose
  SDK запрещён compile-time.
- `s3_tg_command_worker.[ch]`: на host фейковых Telegram replies
  проверено «команда → `s3_tg_send_once` с Bot API strict JSON ACK
  → injected persist callback». `/pause` не подтверждается, если
  нет injected durable safety-stop. Получение callback=true на host
  **не доказывает** storage durability на ESP32.
- Команды: `/start`, `/help`, `/status`, `/users`, `/alerts`,
  `/mode`, `/pause`. `/resume`, `/arm`, `/delete`, `/allow`,
  `/enable` не исполняют никаких опасных действий.
  `/users` сообщает лишь количество пользователей и только когда
  downstream гарантирует `validated_complete=1`; текущий Dahua
  parser всегда возвращает 0, поэтому на реальной системе он не может
  доказать полный список.
  `/mode` сейчас всегда сообщает auto-delete BLOCKED.

### Выполненные проверки на Mac

| Проверка | Фактический результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_tg_commands.sh` | PASS: TG01–TG12 + TG15–TG18, включая новые host worker tests |
| Clang ASan/UBSan | PASS, native parser/HTTPS stub/worker |
| Clang Static Analyzer | PASS, 3 модуля |
| Compile guard для SDK DEBUG/VERBOSE | PASS: намеренный compile FAIL при `CONFIG_LOG_MAXIMUM_LEVEL=4` |
| Telegram mock scenarios | PASS: 200, 401, 302, 429, 500, oversized headers/stream, truncation, read/transport/deadline errors, неверный ACK/owner |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | 19/19 PASS |
| `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | **28/28 PASS**, 27 host runners и ESP-IDF build, финальный после raw JSON control-char fix |
| firmware diag binary | 204720 bytes; compile-only новые объекты, `app_main` не менялся |
| ESP32-S3 hardware, live Telegram bot, Wi-Fi, Dahua user delete, P2P, eFuse/Flash | **NOT RUN** |

Финальный отчёт: build/s3-autopilot/report-20261104T150813Z-52053.json; overall=PASS, 28/28 PASS, hardware_hil=NOT_RUN, firmware_binary_bytes=204720.

### Найденный дефект / remediation

Host-кейс с `/pause\n` обнаружил, что upstream `cJSON`
может принять неэкранированный перевод строки в JSON string.
Это не делает команду действительной, однако нарушает строгость
проверки протокола. Перед `cJSON_ParseWithLengthOpts`
добавлен raw-scan: reject unescaped control bytes in quoted string,
перепроверка escaping. Негативный case перенесён в «malformed JSON
must reject», не заменён на успешный. Повторный runner PASS.
Отдельно mock HTTPS тест ошибочно требовал wipe пользовательского
буфера при отказе чтения **до получения байтов**; уточнён oracle:
response_length=0 — всегда, а wipe требуется для реально полученного
частичного ответа. Тесты частичной очистки сохранены.

## Инженерные ограничения и security review

**P0: это не активный бот.** Нет owner private chat/user provisioning
на ESP32-S3; нет command network owner task, verified protected
`getUpdates` durable cursor, защищённого token store; firmware
`main.c` остаётся диагностическим, Telegram API не вызывается.
Команды также пока НЕ зарегистрированы как меню `setMyCommands`
в настоящем боте. Unit mocks не доказывают физическую работу.

**P0: offset.** Telegram подтверждает update после следующего
`getUpdates(offset > update_id)`. Handler никогда не должен
повышать offset до durably committed cursor после отправки ACK,
иначе при reset потеряются команды. Документированные callbacks
не подменяют проверенную Flash/NVS. Первичная bootstrapping offset
при неизвестном cursor (0) сейчас fail-closed/BLOCKED, не делаем
сброс pending через negative offset. При сбое отправки допустимы
повторы информационного текста.

**P0: /pause.** Callback обязан persistently suspend настоящее
удаление, а не вернуть фиктивный true. Реальный safety-controller
сейчас не подключён; нельзя сообщать «приостановлено» в рабочем боте,
пока HIL не подтвердит остановку. Никакие команды не активируют
auto-delete и не удаляют/изменяют пользователей Dahua.

**P1: security.** Проверка владельца `from.id`+`chat.id`+
private+not-bot — лишь входной контроль на основе Telegram
identity. Компрометация аккаунта владельца или bot token остаётся
риском. Webhook и getUpdates взаимоисключающи; нельзя
параллельно запускать двух poller с тем же bot token. Секрет в URI
требует запрета verbose SDK логов и отдельного live security-review.

**P1: bounded parsing.** JSON bounded 8192 bytes/4 events; слишком
большой batch отклоняется. cJSON разбирает на heap;
нужно измерить heap/PSRAM/stack на аппаратной S3, проверить memory
pressure, timeout, Wi-Fi recovery without reboot, backpressure
сигналов/сообщений и удаление stale TLS/sockets. Если бот не может
опросить очередь более суток, Telegram может удалить старые updates;
нет гарантии восстановления всех старых команд.

**P0 Dahua:** независимое автономное удаление остаётся основной
продуктовой целью FR-11 P0, но не реализовано/не включено,
поскольку read-only snapshot всё ещё unverified completeness и
не проверен write API/защита/mitm в HTTP. Telegram не является
условием подтверждения каждого удаления.

## Следующий безопасный этап

1. Подключить к device owner-task с упорядоченной единственной
   getUpdates сессией, protected durable cursor, защищённым
   owner provisioning, гарантией stop-before-ack для `/pause`.
2. Зарегистрировать меню через `setMyCommands` только по
   отдельному разрешению на работу с настоящим ботом.
3. Провести HIL на тестовом ESP32-S3 без удаления пользователей,
   с реальной потерей Wi-Fi/интернета, ошибкой token/429 и
   повтором update при power cut.
4. Только после отдельно проверенного Dahua delete API и
   security gate проводить испытание на отдельном тестовом аккаунте
   с отдельным согласием; production auto-delete пока OFF.

Официальный Telegram Bot API: https://core.telegram.org/bots/api —
`getUpdates`, `sendMessage`, `setMyCommands`.
