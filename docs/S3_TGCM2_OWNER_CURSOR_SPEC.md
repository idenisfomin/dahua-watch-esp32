# S3-TGCM2 — Telegram owner loop, защищённый cursor и меню, offline

Дата: 2026-11-04. Ветка `lab/s3-tgcm2-owner-cursor-20261104`.
До написания кода: исходная S3 `app_main` — диагностическая; TGCM1
`s3_tg_commands`, `s3_tg_updates_https`, `s3_tg_command_worker`,
`s3_telegram_delivery` существуют в виде compile-only/host-only. Wi-Fi
owner/recovery FR-01, защищённое хранилище, owner provisioning и
аппаратная авторизация ещё НЕ прошли release gates.

## Цель

Подготовить **один owner-task polling step** для входящих Telegram-команд
и проверяемую точку хранения подтверждённого update_id.
`getUpdates` не должен подтверждать никакие события Telegram до
реального verified `sendMessage` ACK и **durable commit** каждого ID.
`/pause` отвечает об успехе только после idempotent durable suspension.
Предусмотреть отказ сети и смену Wi-Fi epoch между вызовами.
Секреты не в Git/binary/логе, нет новых входящих портов. Не запускать
реальные запросы, не прошивать ESP32.

### Граница разрешений

Разработать и скомпилировать исходники и SDK-adapter, тесты в host.
Нельзя: менять конфигурацию живого Telegram-бота, вызывать реальный
`setMyCommands`, прошивать/перезапускать ESP32 или Dahua,
передавать секреты/удалять пользователей.
Пример работающего инструмента не считается действующей прошивкой.

## Алгоритм owner-loop

1. Только один owner. Конфигурация с owner numeric user/chat ID,
   ссылкой на переданный **volatily** действительный Telegram token и
   chat string, уже защищённый authenticated provisioning. Токен
   не загружается из обычной NVS/Flash и не выводится.
2. При каждом `tick`: проверить network-admission epoch и монотонное
   время; read_protected_cursor возвращает значение >0,
   согласованное с текущим owner binding/generation; любой отказ ⇒
   BLOCKED (не skip pending queue).
3. `getUpdates(offset=durable_id+1)` выполняется только при сетевом
   admission и отсутствии конкурентного poller/webhook. Ограниченный
   HTTPS-клиент TGCM1, short bounded response; **вызывающий контур**
   обязан гарантировать отзыв/retirement сокетов до следующего epoch.
4. После I/O повторно проверить network epoch; затем строго разобрать
   JSON; при ошибке/недостоверном ID ⇒ BLOCKED, cursor НЕ трогать.
5. `worker`: только verified owner + private chat → команда;
   `sendMessage` ACK от Bot API → `durable_commit(new_id)`;
   callback удостоверяет monotonic store readback.
   После любой ошибки сохранить старый durable cursor (надежно
   неизвестный ACK: повторить можно только read-only текст).
   Worker нет доступа к `deleteUser`, `arm`, `allowlist`.
6. `/pause` требует отдельный успешно durably confirmed safety
   controller; если его нет, command не подтверждается и cursor не
   растёт. Бот не утверждает, что остановка выполнена.
7. Сбой сети ⇒ bounded backoff 5/10/20/40/60 секунд; восстановление
   должно происходить без reboot при наличии рабочей Wi-Fi owner
   архитектуры. Чтение/сохранение курсора и неверный JSON ⇒ sticky
   BLOCKED до безопасного восстановления, не удалять очередь.
8. Буферы `getUpdates` 8192 bytes + TGCM1 send buffers выделяются
   caller statically, не на FreeRTOS stack; секреты только в
   строго ограниченной volatile области, wiped owner on stop.

## Защищённый cursor (ESP-IDF 5.5.6)

- Новый ESP-IDF adapter к существующему `guard_sec` NVS partition.
  **Никакой автоматической инициализации/генерации HMAC keys, eFuse,
  стирания или миграции обычной NVS.**
- Release gate на compile flags Secure Boot v2 + Flash Encryption
  release mode + HMAC NVS Encryption, runtime probe, partition exists;
  запись и чтение only in previously initialized secure NVS.
  При текущей `sdkconfig` gate всегда отказывает.
- Точный blob (schema, provision generation, owner ID, private chat ID,
  cursor), readback after commit, monotonic check. Reject missing,
  stale, corrupt/mismatched binding; no auto-initialization/rewind.
  Blob не содержит token. NVS power-cut/rollback и реальная
  криптографическая целостность пока НЕ подтверждены HIL.
- Первичный cursor `>0` должен быть создан отдельным
  **authenticated** owner provisioning, а не из первого пришедшего
  update, `-1`, или непроверенной строки.
- Отказ read/write не преобразуется в пустую очередь. Не считать
  `nvs_commit` доказательством независимого monotonic antirollback
  floor.

## Меню бота

Командное меню `setMyCommands` — отдельная POST-команда к Bot API.
Готовить только статический bounded JSON со scope private-owner-chat
и нормальными BotCommand names без slash; регистрация на живом
боте запрещена до owner provisioning и отдельного user permission.
Никакого автоматического `setMyCommands` на reboot устройства.
Поскольку menu UX не является security control, обработчик TGCM1
проверяет владельца независимо от наличия меню.

## Независимый oracle

| ID | Сценарий | Ожидаемое |
| --- | --- | --- |
| T21 | нет owner/token/cursor/backend/network | NO IO, BLOCKED/NOT_READY |
| T22 | validated poll, 2 сообщения, send ACK, durable commit | курсор продвигается по одному update, без replay |
| T23 | unauthorized/group, unknown commands | нет доступных действий |
| T24 | сеть исчезла до/после GET / во время POST | no unsafe commit, retry/backoff |
| T25 | invalid JSON/stale ID | sticky BLOCKED, без cursor movement |
| T26 | ошибка durable read/commit | sticky BLOCKED, никакого повторного getUpdates с новым offset |
| T27 | /pause нет реализации/ошибка | нет ложного успеха |
| T28 | повтор boot из сохранённого cursor и power cut mock | отсутствие skip, безопасный replay |
| T29 | NVS: config off / keys missing / no partition | ESP_ERR_NOT_SUPPORTED/invalid, no writes |
| T30 | NVS: invalid blob, wrong owner/gen, rollback, partial set/commit/readback | fail-closed |
| T31 | Host ASan/UBSan, Clang Static Analyzer, ESP-IDF compile | PASS |
| T32 | Firmware app_main, Wi-Fi HIL, real Telegram, NVS encrypted HIL | NOT RUN; no activation |
| T33 | SDK bridge при выключенных HW-гейтах, неверной binding | NO IO/return error |
| T34 | SDK bridge с mocked pre-existing secure cursor | Последовательный HTTPS fetch/POST, commit |
| T35 | SDK bridge epoch change и отсутствие durable pause | No premature cursor movement/false success |
| T36 | Изменение epoch во время sendMessage POST | Не принимать ACK, не фиксировать курсор |

Официальные документы: https://core.telegram.org/bots/api
(`getUpdates`, `setMyCommands`) и
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/storage/nvs_flash.html
(`nvs_set_blob`, `nvs_commit`, NVS encryption). Источники
описывают API, **не подтверждают** надёжность нашей конкретной платы.
