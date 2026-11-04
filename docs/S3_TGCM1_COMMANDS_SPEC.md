# S3-TGCM1 — команды Telegram для Dahua Guard (ТЗ и oracle до кода)

Дата: 2026-11-04. Ветка `lab/s3-telegram-commands-20261104`. Состояние: HOST/COMPILE ONLY.

## Факты и границы

Проверено: `s3_telegram_delivery.c` умеет отправлять `sendMessage` и подтверждать Bot API ACK; `s3_telegram_https.c` — HTTPS-only outbound; нет `getUpdates`, inbound parser, Telegram command owner/task, защищённого persisted offset или автоматического delete. `main.c` S3 — PSRAM diagnostic. Тесты команды должны быть локальными/синтетическими, без токена или запросов Telegram.

Пользователь требует автономный auto-delete как основную функцию: Telegram — управление и оповещение, а не подтверждение каждой операции. Из-за непроверенного Dahua read/write API, полноты snapshot и HTTP/MITM остаётся **BLOCKED** для реального удаления.

## Команды первого этапа

`/start`, `/help`: справка; `/status`: состояние мониторинга; `/users`: **только количество**, и лишь при independently validated complete snapshot; `/alerts`: количество pending alerts (если telemetry прошла валидацию); `/mode`: текущий release gate удаления (в этом этапе всегда OFF); `/pause`: только **запрос безопасной остановки**, без ложного подтверждения её исполнения. `/resume`, `/arm`, `/delete`, `/allow`, `/enable` НЕ поддерживаются и не должны запускать какие-либо действия.

## Контракт

1. Offline C11 parser `s3_tg_commands.[ch]` принимает одну JSON-обёртку Bot API `getUpdates` (ok=true, result=array) максимум 8192 байт, не более 4 элементов. Проверки: JSON depth/duplicate critical keys, update_id positive integer <=2^53-1 and строго возрастающий, отсутствие лишнего JSON и NUL. Ни одна ошибка не приводит к частичному принятию batch.
2. Owner: `from.id` И `chat.id` совпадают с отдельно предварительно provisioned user/chat ID; `chat.type=private`, `from.is_bot=false`. Неизвестные/неавторизованные события игнорируются, **без ответа**. Username и сообщения из групп не дают прав.
3. Один допустимый Telegram command — ровно одно из перечисленных слов без аргументов, специальных символов, пробелов или чужого `@bot` (избегаем неоднозначного маршрута). Сообщения без команды игнорируются; неизвестные slash-команды возвращают только фиксированную справку (без секретов).
4. Декодер не пишет в сеть, не хранит данные, не меняет allowlist и не выдаёт erase/delete. `/pause` отмечает action `SAFETY_SUSPEND_REQUEST`; отдельный **ещё не реализованный** owner-task обязан применить и зафиксировать остановку до ответа об успехе. Пока этот обработчик отсутствует, настоящий бот не должен заявлять, что удаление приостановлено.
5. Read-only rendering `s3_tg_commands_format_reply` принимает строго типизированную модель фактического состояния. Для `/users` при `validated_complete=0` всегда возвращает «не подтверждён», никогда не печатает имена/пароли/токены. Значение состояния вводится внешним источником; unit test fixture не свидетельствует о реальном Dahua.
6. HTTPS-only adapter `s3_tg_updates_https.[ch]` делает ограниченный GET `api.telegram.org`, certificate bundle + hostname validation, no redirects/HTTP fallback, short polling `getUpdates?offset=N&limit=4&timeout=0&allowed_updates=[%22message%22]`. Никаких входящих портов на ESP32. SDK DEBUG/VERBOSE невозможны при компиляции (URI содержит bot token).
7. **Crucial offset semantics:** следующий `getUpdates(offset=previous_id+1)` подтверждает предыдущие события на сервере Telegram. Перед продвижением offset должны быть завершены действия, проверен ACK `sendMessage` для нужных ответов и аутентифицированно сохранён durable cursor. После потери питания нельзя менять offset по RAM state. Пока нет protected durable cursor и production network owner, API не вызывается из `app_main`.
8. Без токенов/чат ID клиента, без Telegram Bot API вызовов, без прошивки, Dahua или автоделета. Меню бота через `setMyCommands` — отдельная задача после безопасного подключения; наличие команд в parser не регистрирует меню в Telegram.

## Независимый oracle

| ID | Сценарий | Ожидаемое |
|---|---|---|
| TG01 | 7 известных owner private команд | Коды действий/ответов строго типизированы |
| TG02 | неверный from.id / chat.id / group / bot | IGNORE без выдачи данных |
| TG03 | неверная/редактированная message, unknown /armed или /delete | Нет опасного действия |
| TG04 | повторный или старый update_id | Не обрабатывать повторно; порядок нарушен → reject |
| TG05 | duplicate JSON keys, broken JSON, \\u0000, trailing garbage | REJECT entire batch |
| TG06 | 5 updates, size>8192, слишком большой numeric id | REJECT entire batch |
| TG07 | несколько сообщений, включая игнорируемое | Сохранять порядок и update_id |
| TG08 | /users с unverified snapshot | «не подтверждён», не выдавать count как достоверный |
| TG09 | /pause | Только request, никакого изменения policy/real RPC |
| TG10 | getUpdates HTTP 200 full / 401 / 302 / 429 / 500 / >cap / truncated / timeout | fail-closed + no response on failure; TLS host options verified by host stub |
| TG11 | невалидный token / offset / input | Reject до сети |
| TG12 | `CONFIG_LOG_MAXIMUM_LEVEL >3` | Compile must FAIL |
| TG13 | S3 build и regressions | PASS; app_main не активирован |
| TG14 | сеть ESP32/Telegram, HIL, durable cursor, owner provisioning | NOT RUN/BLOCKED |

Официальный Telegram Bot API: https://core.telegram.org/bots/api — `getUpdates`, `Update`, `Message`, `setMyCommands`. `getUpdates` нельзя использовать параллельно с webhook, и повторные вызовы с повышенным offset подтверждают предыдущие обновления. Внешний транспорт не считается работающим, пока не проверен на HIL.

## Дополнение к алгоритму — command-worker (до его интеграции в сеть)

`s3_tg_command_worker.[ch]` — один владелец, одна порция:
`getUpdates` парсер → проверка `from.id`, `chat.id` →
фиксированный ответ → `s3_tg_send_once` с подтверждённым
Bot API `sendMessage` JSON ACK → `commit(update_id)` с
**долговременным** результатом. Только после такого commit
разрешается следующий запрос `getUpdates(offset=committed+1)`.
Неизвестное/чужое обновление отмечается обработанным без ответа.
`/pause` требует `pause_cb()`, который возвращает true ТОЛЬКО
после реального durably confirmed safety-stop; иначе нет
ответа «остановлено» и нет продвижения cursor.

Эти callbacks являются обязательствами инфраструктуры, которой ещё
нет. Их успешные ответы в тестах — **симуляция**, а не
доказательство durable NVS или реального pause на устройстве.
Никакой `/resume`, `/delete`, `/arm`.
После падения `sendMessage`/commit допускается повтор текстового
ответа; автоматические разрушительные действия не выполняются.

| TG15 | Нет durable pause callback / отказ callback | Нет ответа об успехе, cursor не движется |
| TG16 | Неверный sendMessage chat / отказ transport | Нет commit, прежний cursor |
| TG17 | Отказ durable commit после sendMessage ACK | cursor не движется, ответ может продублироваться |
| TG18 | Последовательная обработка IGNORE и известных команд | Последовательные commit; без приёма неавторизованного update как команды |
