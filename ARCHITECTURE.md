# ARCHITECTURE — предлагаемая архитектура S3
Статус: проект, НЕ описание уже работающей S3-прошивки.
Основа: ESP-IDF; версия SDK, компоненты и partition table будут зафиксированы после обследования платы и стенда.

## 1. Схема взаимодействия
Telegram API ⇐ исходящий HTTPS ⇐ [ESP32-S3 Dahua Guard] ⇒ Dahua RPC/API в локальной сети
                                             ↕
                                зашифрованное хранилище/очередь
                                             ↕
                               физический режим обслуживания

Для Dahua предпочтителен HTTPS с проверкой подлинности, если его поддержка будет подтверждена. При HTTP — только VLAN/ACL и явное принятие остаточного риска. На ESP32 нет входящего сервера и проброшенных портов.

## 2. Логические модули (планируемые)
| Модуль | Обязанность | Контракт/результат |
| --- | --- | --- |
| platform_boot | Инициализация, self-check, watchdog и причины перезапуска | boot_status |
| config_store | Безопасная конфигурация, schema version, atomic update | load/save/validate config; без утечки секретов |
| provisioning | Физически разрешённая первичная настройка | временная сессия обслуживания; отключена в штатном режиме |
| network | Wi-Fi, DNS, время, диагностика доступности | CONNECTED/DEGRADED и причины |
| dahua_transport | Тайм-ауты, RPC-сессия и аутентификация, парсинг | типизированный Result: ok/error, без «пустых» фальшивых результатов |
| dahua_users | Получение полного валидного snapshot | UsersSnapshot с признаком полноты и меткой времени |
| dahua_logs | Чтение/пагинация журналов (если поддерживается) | LogBatch с полнотой/курсором |
| detector | Сравнение снимков и дедупликация событий | SecurityEvent + confidence/source |
| policy | allowlist, блокировки и необратимые операции | Decision: alert_only/blocked/eligible; удаление вынесено в отдельный механизм |
| alert_outbox | Ограниченная очередь, приоритет и повторные попытки | queued/delivered_to_api/failed, без гарантий прочтения |
| telegram_client | HTTPS Bot API, проверка сертификата/hostname | результат отправки + код ошибки, без вывода token |
| updater | Проверка версии, подписанной OTA, rollback | pending/valid/rollback/failure |
| diagnostics | Метрики, безопасные ошибки, журнал состояния | без паролей, токенов и данных сессий |

Названия и интерфейсы предварительные; точная C/ESP-IDF структура появится после фиксации требований и версии SDK.

## 3. Модель данных
- DeviceConfig: schema_version, device_id, сеть, Dahua endpoint, ссылочные идентификаторы секретов, параметры poll, Telegram routing.
- SecretStore: индивидуальные Wi-Fi/Dahua/Telegram секреты с защищённым хранением; plaintext не записывается в логи.
- UsersSnapshot: observed_at, список нормализованных имён и идентификаторов при наличии, validated_complete, source, fingerprint.
- SecurityEvent: event_id, type, observed_at, source, subject, severity, delivery_state. Не считать имя actor доказательством физической личности.
- Allowlist: version, явно подтверждённые аккаунты, неизменяемые защитные правила; неизвестный аккаунт не становится доверенным автоматически.
- PollCursor: last_success, window/offset, dedup state. Курсор обновляется только при успешной обработке.
- AlertRecord: event_id, created_at, retry_count, next_attempt, state. Лимит размера/износа и политика переполнения подлежат измерению.
- Схемы — логические, не API-контракты Dahua и не реализованные структуры C.

## 4. Состояния
Основное устройство:
UNPROVISIONED → PROVISIONING → MONITORING.
Из MONITORING при ошибках → DEGRADED; после восстановления и валидации → MONITORING.
Из любого рабочего состояния при проблеме целостности/критической конфигурации → SAFE_MODE (не выполнять разрушительные действия).

Контур **автономного удаления** — центральный механизм после однократной защищённой первичной настройки:
DISARMED (при первичной установке и после reset без восстановленного защищённого журнала) → ELIGIBLE (подтверждён полный снимок и разрешённый список) → ARMED (только после owner provisioning и выполнения release gates) → SUSPENDED (любой сомнительный результат, сбой связи или изменение разрешённых аккаунтов). Telegram не участвует в подтверждении каждой операции.
Офлайн-модель с двумя наблюдениями и ограничением попыток — `s3_autodelete_model.[ch]`, см. `docs/S3_AD1_AUTONOMOUS_DELETE_MODEL_SPEC.md`. Она НЕ активирована в `app_main` и никогда не выдаёт production admission. Пока HTTP без изоляции и без аутентичности транспорта, использование модели не решает риск MITM.

## 5. Цикл наблюдения
1. Проверить конфигурацию, сеть и необходимость синхронизации времени.
2. Пройти аутентификацию Dahua с ограниченным числом повторов.
3. Получить полный валидный список пользователей; ошибки/неполнота → DEGRADED, старый снимок НЕ перезаписывать.
4. Сравнить с предыдущим подтверждённым снимком; события стабильно идентифицировать и поставить в outbox.
5. При доступности проверить журналы отдельным источником; ошибки логов не обнуляют результаты снимка.
6. Обновить cursor/snapshot после успешной обработки. Сохранить состояние износоустойчиво.
7. Отправить уведомления в Telegram с backoff; не блокировать опрос неопределённо долгой отправкой.
8. Потенциальное удаление — строго отдельная gated state machine с повторным чтением и подтверждением исхода.

## 6. Ресурсы и планирование
- Flash 16 МБ обнаружена esptool на данном экземпляре; диагностика чипа сообщает 8 МБ PSRAM, но реальная аллокация/чтение/запись пока не испытана.
- PSRAM не заменяет внутреннюю SRAM; критичные буферы, TLS-операции и секреты распределять после профилирования.
- Partition table: bootloader, partition table, NVS/keys, OTA metadata, две app partitions и необходимые data partitions. Проверенный только генератором предварительный вариант для 16 МБ Flash (два OTA-слота по 4 МиБ) описан в [docs/T104_PSRAM_MEMORY_OTA_PLAN.md](docs/T104_PSRAM_MEMORY_OTA_PLAN.md). Реальная разметка устройства НЕ изменена; production-решение требует профилирования и security review.
- Потоковые/ограниченные JSON-парсеры, лимиты документов, тайм-ауты HTTP, bounded queues, ограничения стека и heap — обязательны.
- Риск износа Flash от частых записей; сохранять только необходимые изменения с контролируемой частотой.

## 7. Проверки архитектуры
- Контрактные фикстуры API Dahua: версии прошивки, login, full snapshot, ошибки, pagination и права.
- Тестирование дедупликации, атомарного обновления снимка и пропущенных интервалов.
- Fault injection: обрыв соединения, недоступность DNS/NTP/Telegram, reset в момент записи, ошибка HTTP, неполный JSON.
- Аппаратные тесты на ESP32-S3: heap/stack, поведение USB, PSRAM, OTA+rollback и security provisioning.

## 8. Официальные источники
- ESP32-S3 Flash/PSRAM: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/flash_psram_config.html
- ESP32-S3 Secure Boot v2: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/secure-boot-v2.html
- ESP32-S3 NVS: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_flash.html
- Действующий SECURITY_PRODUCTION_PLAN.md написан для C3; параметры eFuse/ROM/Flash нельзя механически переносить на S3.

## TGCM1 — входящие Telegram-команды, compile-only (2026-11-04)

Отдельный исходящий `getUpdates` через TLS с CA/hostname
(`s3_tg_updates_https.c`) → ограниченный decoder с проверкой
двух Telegram ID, private chat и update_id
(`s3_tg_commands.c`) → однопоточный worker
(`s3_tg_command_worker.c`) → `sendMessage` с проверенным ACK →
authenticated durable update cursor (ещё не реализован).
`/pause` требует отдельного durable safety-stop callback до
ответа об успехе; пока owner-task не подключён и HIL не выполнен.
Worker не имеет Dahua RPC, не активирует и не удаляет пользователей.
Уведомления остаются независимым outgoing потоком; Telegram не
подтверждает автономное удаление. `app_main` по-прежнему diagnostic.

## TGCM2 — связка Telegram network-owner (compile-only)

`owner network_epoch` (подтверждение из будущего Wi-Fi owner,
НЕ из GOT_IP/has_ip) → `s3_tg_owner_loop` →
protected `s3_tg_secure_cursor` read →
`s3_tg_updates_https_get` → strict `s3_tg_commands_decode` →
`s3_tg_command_worker` → verified `s3_tg_https_post` ACK →
protected NVS commit/readback → следующий `getUpdates`.
`s3_tg_owner_service_espidf` связывает имеющиеся SDK функции
через указанные callbacks, не стартует task/сеть сам.
Первый cursor и owner/token нельзя автоматически извлекать из
сообщения Telegram; требуется внешнее аутентифицированное provisioning.

Без validated network epoch, защищённого cursor, hardware secure
config и отдельного HIL нельзя запускать цикл на реальной плате.
Статическое меню `setMyCommands` — только UX, не auth mechanism.
Задача не затрагивает автономный модуль удаления.

## TGCM3 — protected Telegram initial setup (пока compile-only)

Future authenticated physical provisioning (не реализован) →
`s3_tg_bootstrap_model` policy →
`s3_tg_secure_owner_store` (`guard_sec/tg_owner/bundle`) →
`s3_tg_secure_cursor_seed_once` (`guard_sec/tg_cursor/state`) →
readback обеих записей → external owner-loop admission (пока OFF).
One-shot без overwrite, cleanup при ошибке, отсутствие atomicity
между двумя NVS keys и отсутствующий owner proof — явные blockers.
`app_main` остаётся PSRAM diagnostic. Секреты не в Git/CLI/logs.

## TGCM4 — уточнение текущего compile-only пути (2026-11-04)

Исторические формулировки выше о PSRAM/cursor не описывают текущий код:
TGCM2 cursor adapter есть, аппаратная надёжность его ещё не доказана.
TGCM4: future physical+entropy coordinator -> fixed HMAC owner session ->
protected-init gate -> stopped-only pause + owner + cursor -> recovery
validation -> future network owner. Token выдаётся только после полного
набора; missing/corrupt/mismatch => BLOCKED, no boot repair. Три NVS keys
не atomic transaction. Secure init marker — software lifecycle evidence,
не anti-rollback или hardware attestation. Reinit/deinit только single owner.
HMAC backend, NVS gate и recovery compile-only; app_main не изменён.
[ТЗ](docs/S3_TGCM4_OWNER_RECOVERY_SPEC.md).

## TGCM5 — граница заводского доверия, не поведение прошивки (2026-11-05)

Офлайн-профиль намерений отделяет проектные роли ключей и разметку Flash
от реального eFuse inventory и необратимого provisioning.
Кандидат: таблица на 0x10000, два OTA-слота по 7 MiB, отдельный guard_sec;
текущая прошивка использует старую single-app разметку.
Проектные роли XTS128 + два HMAC + три SB digest занимают 6/6 блоков.
KEY_PURPOSE=USER не доказывает, что хоть один блок свободен.
Статический валидатор никогда не выдаёт production admission.
Нужны отдельный аппаратный gate, доверенный floor, OTA/recovery,
owner coordinator, stop/drain и HIL. TGCM4 остаётся compile-only.
См. docs/S3_TGCM5_KEY_OTA_ARCHITECTURE.md.

## TGCM6 — независимый источник свежести (2026-11-05)

Символический factory manifest не является аттестацией платы.
Роли XTS/HMAC и Secure Boot digest разделены, но физические слоты
и материал ключей неизвестны. Восстановление требует authenticated state
и независимого монотонного floor. Даже MODEL_MATCH не даёт production допуск.
Планируемый порядок: реальный stop/drain, durable запись state,
advance внешнего floor, финальная сверка; при несовпадении STOPPED,
без автоматического ремонта. На устройстве не реализовано.
[ADR](docs/S3_TGCM6_FLOOR_RECOVERY_ADR.md).

## TGCM10 — граница доверия mock witness (2026-11-05)

Host-only contract HMAC-SHA256 связывает лишь тестовые поколения,
snapshot SHA-256, synthetic device/witness IDs и nonce. Он не
обеспечивает аппаратной независимости counter, защищённой генерации
nonce, восстановления после power-cut или crypto custody. Полный replay
снимка, счётчика и challenge может пройти модель; release BLOCKED.
Прошивка не изменена. См. docs/S3_TGCM10_RECEIPT_CONTRACT_SPEC.md.
