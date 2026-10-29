# T-201 / T-202 — фундамент безопасного чтения Dahua на ESP32-S3

Дата: 2026-10-29. Статус: **частичная реализация, не интегрировано с сетью**.
Ветка: `lab/t201-t202-readonly-foundation` от `51c849f`.

## Подтверждённые исходные данные

- ESP32-S3 с ESP-IDF v5.5.6, 16 МБ Flash и 8 МиБ PSRAM; предыдущие
  аппаратные T104-C/D1 завершены, но новая ветка **не прошивалась**.
- На C3 проверены **исходники** `DahuaGuardC3.ino`: `global.login`,
  `userManager.getUserInfoAll` и `userManager.deleteUser`.
  Поведение протокола на конкретной Dahua S3 здесь НЕ подтверждалось.
- `T-102` остаётся BLOCKED: целевая модель будущей установки
  **DHI-NVR2216-I** теперь известна, однако модель/firmware
  лабораторной системы и версия firmware целевого NVR не сообщены;
  реальные обезличенные ответы отсутствуют.
  [Матрица](DAHUA_COMPATIBILITY_MATRIX.md).
- Официальный источник ESP-IDF v5.5.6:
  https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-guides/wifi.html

## Реализованные компоненты

### `dahua_snapshot.c/h`

Это **только парсер и строгий контракт** ответа списка пользователей,
но не Dahua transport и не подтверждённый мониторинг.

- Лимит JSON 16 КиБ, максимум 64 аккаунта.
- Обязательные поля: `id` соответствует ожидаемому RPC ID,
  `result` — bool true, `params.users` — непустой массив.
- Имя — 1–31 символ `A-Z a-z 0-9 _ . -`, Group — необязательная
  строка с контролем длины и управляющих символов.
- Отказ на пустой список, неверные типы, дублирующиеся поля
  `id/result/params/users/Name/Group`, дубликаты имён (сравнение
  без учёта регистра), неправильный RPC ID, слишком большой ответ,
  недопустимые символы, встроенный NUL/escaped NUL, остаточный мусор
  после JSON. При ошибке выходная структура полностью очищается.
- `result=false` без `params` классифицируется `SNAP_REJECTED`.
- При корректном формате `SNAP_FORMAT_VALID_UNVERIFIED`,
  `validated_complete=0`. Это намеренно: нельзя считать массив
  полным, пока не получены модель и реальные contract fixtures.
- В структуре 64 элемента `snapshot_user_t`; объём около 5 КиБ.
  **Не размещать всю структуру в стеке app_main**, выделять
  с явным лимитом подходящего heap и проверкой ошибок.

### `wifi_retry.c/h`

Только детерминированная политика retry: 1, 2, 4, 8 секунд,
далее 300 секунд после пяти неудач. Это **не** Wi-Fi-менеджер;
подключение к роутеру и получение IP пока не реализованы.
Не добавлены Wi-Fi-пароли, SSID, Telegram token, Dahua credentials.

## Проверки

- `tests/host/run_snapshot.sh` — C11 host-тесты на официальной
  `cJSON.c` из установленного ESP-IDF 5.5.6: позитивный ответ,
  wrong id, rejected, missing fields, zero users, invalid name,
  duplicate names/keys, truncated JSON, trailing junk, oversize
  и случай escaped NUL. Все фикстуры **синтетические**, не реальные
  ответы конкретного Dahua.
- `tests/host/run_wifi_retry.sh` — проверка всех ступеней задержки
  и насыщения при большой последовательности ошибок.
- ESP-IDF v5.5.6: `idf.py reconfigure`, `idf.py build`,
  `idf.py size` — PASS. Оба новых .c файла скомпилированы как
  отдельные объекты ESP-IDF main component, но из `app_main`
  не вызываются; поэтому размер итогового образа **204720 байт**
  (`0x31fb0`) остаётся таким же, как у лабораторной T104-D1
  (линкер исключает неиспользуемые функции). Это **не** проверка
  работы Wi-Fi или Dahua.
- `clang --analyze` для `dahua_snapshot.c` — 0 diagnostics.
- `tests/host/run.sh` (T104-C regression) — PASS,
  `tests/host/run_t104d.sh` (T104-D regression) — PASS.
- `git diff --check` — PASS.

## Что НЕ реализовано

- Нет драйвера STA/reconnect с обработкой `WIFI_EVENT`/`IP_EVENT`;
  к роутеру не подключались, Wi-Fi-трафика не было.
- Нет provisioning, NVS Encryption, Secure Boot, Flash Encryption.
  Не переносить C3 пароль из обычной NVS и не вшивать его в приложение.
- Нет реального Dahua RPC2 transport/login/session, сетевых тайм-аутов,
  TLS/HTTPS или проверки полноты списка на конкретной модели.
- Нет сравнения снимков, Telegram-уведомлений, очереди и auto-delete.
  **Ни один destructive Dahua API не присутствует в S3-коде.**
- Старое приложение T104-D1 по-прежнему на плате; запись новой
  прошивки только по отдельному разрешению.

## Следующий этап

1. Проверить на тестовом регистраторе Dahua модель/версию firmware
   и реальные обезличенные ответы. Не логировать сессионные ID,
   challenge, пароли и чувствительную конфигурацию.
2. Спроектировать доверенное индивидуальное provisioning,
   политику NVS Encryption и поддержку холодного старта без секретов.
3. Реализовать STA state machine ESP-IDF v5.5.6, backoff, событие IP,
   обработку disconnect/invalid time, тесты выключенного роутера.
4. Реализовать только read-only RPC2 с тайм-аутами, лимитом ответа
   и политикой fail-closed, затем Telegram через HTTPS CA/hostname.
5. Профилировать T104-D2 под реальной нагрузкой Wi-Fi/TLS/Dahua,
   не переносить стеки в PSRAM без отдельных измерений.
