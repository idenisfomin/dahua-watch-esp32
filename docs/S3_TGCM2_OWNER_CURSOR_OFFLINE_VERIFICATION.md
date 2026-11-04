# S3-TGCM2 — Telegram owner/cursor/menu: технический отчёт

Дата: 2026-11-04. Branch `lab/s3-tgcm2-owner-cursor-20261104`.
Изначально clean HEAD `9cb5a56`; doc-first commit `033cb2e`.

## Фактическая реализация

1. **Owner-loop** `s3_tg_owner_loop.[ch]`: один owner, bounded
   getUpdates → TGCM1 strict decode → verified sendMessage ACK
   → durable cursor commit + readback. Внешний callback обязан
   предоставлять монотонную network epoch; смена запрещает принимать
   результат старого TLS/HTTP. Backoff 5/10/20/40/60 s на временные
   ошибки, sticky FAULT при ошибке JSON/durable store/clock rollback.
   Используется caller-allocated workspace (8KiB inbound + TGCM1
   send buffers), без скрытого локального стека размером 8KiB.
2. **Protected cursor** `s3_tg_secure_cursor.[ch]`: ESP-IDF
   `nvs_open_from_partition("guard_sec", "tg_cursor", ...)`.
   Версия, provisioning generation, owner user/chat и cursor привязаны
   одним blob; монотонный update_id, `nvs_set_blob`, `nvs_commit`,
   закрытие, повторное открытие/проверка. Без автоматического создания
   начального ID, без Flash/NVS erase, без генерации аппаратных ключей.
   Compile flags + runtime secure boot/flash encryption release/HMAC NVS
   gate; при текущей sdkconfig **fail closed**.
3. **Bot menu** `s3_tg_bot_menu.[ch]` и
   `s3_tg_bot_menu_https.[ch]`: статический scope
   `{"type":"chat","chat_id":<private-owner-chat>}`,
   7 безопасных команд; фиксированный TLS-only POST
   `api.telegram.org/bot<TOKEN>/setMyCommands`, без HTTP fallback,
   redirect или повторов. Проверяется strict Bot API JSON
   `{"ok":true,"result":true}`. Меню ещё **не зарегистрировано**
   в настоящем Telegram.
4. **SDK bridge** `s3_tg_owner_service_espidf.[ch]`: связывает
   существующий `s3_tg_updates_https_get`, `s3_tg_https_post`,
   защищённый cursor и injected network epoch/telemetry/safety-pause.
   `prepare()` выполняет только preflight/чтение существующего
   secure cursor и отказывает без ключей; `poll_once()` отдельно
   вызывается владельцем. Не инициирует Wi-Fi, TLS, NVS, task или
   `app_main` автоматически. Реальной FreeRTOS owner task/рабочей
   ESP32 пока **нет**.
5. Проверен код предыдущих TGCM1 модулей без их переписывания.
   `/pause` через durable callback; mock callback `true` —
   не доказательство безопасной остановки.

## Запущенные проверки (Mac, synthetic)

| Команда/цель | Результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_tg_owner_cursor.sh` | PASS: owner, SDK bridge, menu, HTTP stub, NVS security gates ON/OFF, fault cases |
| ASan/UBSan & Clang Static Analyzer | PASS в рамках host runner |
| TLS mock menu POST | PASS: code paths HTTPS, CA, hostname, 401, 302, 429, 500, timeout, truncation, write/read errors |
| Принудительный CONFIG_LOG_MAXIMUM_LEVEL=4 | Ожидаемый отказ компиляции PASS (URI содержит bot token) |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | 19/19 PASS |
| Полный `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | PASS: 29/29, 28 host runners + ESP-IDF v5.5.6 build |
| USB, ESP32-S3 PSRAM/network HIL, real Telegram, Dahua, encrypted Flash/eFuse/NVS | NOT RUN |

Выполненный offline runner: `build/s3-autopilot/report-20261104T170235Z-62536.json`
(первый полный `29/29 PASS`, firmware 204720 B, hardware_hil NOT_RUN).
После дополнительного теста смены network epoch **во время POST**
локальный runner повторно PASS, затем выполнен финальный полный прогон:
`build/s3-autopilot/report-20261104T170527Z-64202.json`,
`overall=PASS`, 29/29 PASS, `hardware_hil=NOT_RUN`,
diagnostic firmware 204720 B.
Native host `sizeof(s3_tg_owner_workspace_t)=13000` bytes,
`sizeof(s3_tg_service_t)=248` bytes. Это НЕ аппаратный
замер heap/PSRAM/stack ESP32-S3.

### Найденные ошибки при разработке

- Host test Windows/macOS `gets` конфликт с C stdio symbol: тестовый
  счётчик переименован в `fetched`, исходные инварианты не менялись.
- Clang -Wsign-compare в mock меню для int vs size_t: исправлен
  безопасным явным cast после проверки положительной длины.
- Проверено, что HTTP client `path` с bot token существует вплоть
  до `cleanup`; очищается на всех выходах без вывода в логи.
- В отличие от синтетических NVS mocks, настоящий NVS может вернуть
  неоднозначный outcome при power-cut. Ошибка запрещает смену
  offset и дальнейшее действие до восстановления.

## Нерешённые P0 ограничения

**Главный результат — не реально работающий Telegram-бот.** Текущая
прошивка S3 остаётся диагностической. Не создана/не активирована
FreeRTOS network owner task, нет проверенного FR-01 Wi-Fi no-reboot
recovery, secure owner provisioning, secure token, HMAC eFuse, NVS
partition deployment и authenticated bootstrapping cursor. В
`firmware/esp32s3/sdkconfig` аппаратные security Kconfig выключены,
следовательно `s3_tg_service_prepare()` НЕ может пройти.
`s3_tg_owner_service` остаётся compile-only integration.

NVS encrypted blob сам по себе не доказывает независимый monotonic
trusted floor и не исключает replay/rollback Flash. Требуется
проверка HIL на отдельном лабораторном экземпляре, power-cut
инъекции и safety review, прежде чем полагаться на durability.
До её завершения `/pause` нельзя подтверждать как применённый.

Token/Telegram user/chat ID не читались, не копировались в исходники,
нет реальных запросов Bot API, включая `setMyCommands`.
Отсутствует одобрение реальных изменений меню. Параллельные getUpdates
или активный webhook несовместимы со второй такой сессией.
Не должно появляться ложной гарантии контроля, если Telegram
задерживает или теряет старые updates.

**FR-11:** автономное удаление Dahua остаётся основной целью,
но не активировано: нет проверенной полноты списка, write API,
anti-MITM для HTTP, аппаратной release-проверки.

## Рекомендованные следующие гейты

1. Отдельный защищённый owner provisioning token+IDs, secure
   initial cursor и защищённое хранение этих данных на физической
   ESP32, проверка Secure Boot/Flash/NVS Encryption на отдельном
   устройстве и сценария восстановления до любых eFuse writes.
2. Подтвердить FR-01 Wi-Fi transport owner epoch, отзыв старых
   TCP/TLS-сессий и выделение памяти/heap/stack, не использовать
   `has_ip` как доказательство безопасности.
3. Пройти HIL без Dahua удаления, проверить команду /status,
   пользовательский /pause, потерю/возврат сети, reboot/power cut,
   Telegram 401/429, persistent cursor и потери уведомлений.
4. Отдельно санкционированное `setMyCommands` с проверенным
   владельцем и настоящим Bot API (не включать автоматически).

## Источники

Telegram Bot API: https://core.telegram.org/bots/api
(confirmed updates / `getUpdates`, `setMyCommands` scope).
ESP-IDF 5.5.6 NVS docs:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/storage/nvs_flash.html
(включая NVS encryption и power-cut limits).
