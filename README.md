# Dahua Watch C3 — ESP32-C3 SuperMini

> Новая независимая лабораторная прошивка для ESP32-S3: [firmware/esp32s3/](firmware/esp32s3/README.md).
> На 2026-10-29 T104-A/B проверены на физической S3 (8 МиБ PSRAM @40 МГц, встроенный memtest OK). T104-C подтверждён двумя HIL-прогонами (7 МиБ одновременно, 18 PASS-шаблонов каждый, без ошибок); см. STATUS.md.
> Материал ниже относится к прежнему Arduino/C3 прототипу.

Прошивка реально собрана и загружена на ESP32-C3, Flash 4 MB, 24.10.2026.
Проверка USB команды `status` успешна. Подключение к рабочему Dahua ещё не проверено.

## Где что находится

- Прошивка: `DahuaWatchC3/DahuaWatchC3.ino`
- CA для HTTPS Telegram: `DahuaWatchC3/telegram_ca.h`
- USB-мастер настройки: `configure.py`
- Скомпилированная прошивка: `build/DahuaWatchC3.ino.bin`
- Резервная копия исходной Flash (4 MB): `esp32c3-backup-original-20261024.bin`
- Журналы компиляции / прошивки: `compile3.log`, `upload2.log`

## Подготовка перед установкой на работе

Нужна сеть **2,4 ГГц** в пределах рабочего Dahua (обычно в Wi-Fi AX72).

Открой Terminal на Mac с подключённой платой:

```bash
cd ~/Projects/dahua-watch-esp32
.venv311/bin/python configure.py status
.venv311/bin/python configure.py setup
```

Укажи: рабочую Wi-Fi сеть и пароль, IP и порт Dahua
(ранее было 192.168.0.202:8088), логин и новый пароль Dahua,
токен Telegram-бота и свой chat_id.
Пароли и токены вводятся в Terminal локально, **не в переписке**.

Создать Telegram-бота: https://t.me/BotFather → /newbot. Открой своего бота,
отправь ему /start, затем во время настройки попроси скрипт вывести доступные chat_id.

Если 2,4-ГГц SSID неизвестен дома, настройки можно задать уже на работе,
подключив плату к ноутбуку по USB. На плате после установки Wi-Fi доступ
к компьютеру не нужен.

## Проверки

```bash
.venv311/bin/python configure.py status
.venv311/bin/python configure.py test
.venv311/bin/python configure.py poll
```

- test отправляет пробное сообщение Telegram (только после настройки Wi-Fi).
- poll один раз проверяет Dahua. Требует локальную доступность регистратора.
- Плата опрашивает Dahua автоматически каждые 30 секунд при наличии сети.
- Типы фиксируемых тревог: создание/удаление аккаунта, изменение прав/паролей,
  вход дополнительного пользователя, изменения конфигурации,
  изменение списка аккаунтов между опросами.
- При создании аккаунта добавляется доступный за последние 60 минут контекст
  действий admin; 2 часа после обнаружения создания отслеживаются конфигурационные изменения.
- actor/admin — это имя, записанное Dahua, а **не доказательство личности**.
- Полная история в 30 тысяч строк на ESP32 не хранится; для полного анализа
  используйте Dahua Watch Python на ПК.

## Безопасность и ограничения

1. Для RPC используется незащищённый HTTP, поскольку на исследованной Dahua HTTPS
   был отключён. Запускать только в доверенной изолированной LAN/VLAN.
2. Секреты лежат в NVS на самой ESP32, которое не зашифровано по умолчанию.
   Устанавливать устройство вне доступа посторонних.
3. Если Dahua и Telegram временно недоступны, уведомления могут быть
   пропущены. Архив и гарантированная очередь отправки пока не реализованы.
4. При более чем 500 записях за окно опроса программа анализирует только
   последние 500 и сигнализирует о переполнении (если Telegram доступен).
5. Некоторые API-входы не появляются в журнале Dahua. Отсутствие события в
   журнале не доказывает отсутствие подключения.
6. TLS Telegram проверяется по сертификату Go Daddy Root G2. При смене
   удостоверяющего центра со стороны Telegram прошивке потребуется обновление.
7. Пока нет онлайн-проверки с реальным регистратором — сначала протестировать
   на работе. Не выключать P2P или другие способы доступа до подтверждения VPN.

## Восстановление прежней прошивки

Резервная копия на Mac сохранена до установки Dahua Watch.
Восстановление **заменяет содержимое всей Flash**, включая настройки.
Не выполнять без отдельного решения и необходимости:

```bash
cd ~/Projects/dahua-watch-esp32
.venv311/bin/python -m esptool --port /dev/cu.USB_SERIAL_REDACTED write-flash 0x0 esp32c3-backup-original-20261024.bin
```

## План следующих этапов ESP32-S3 (2026-11-03)

- **[Единый мастер-промпт + объединённая документация N1–N7](docs/S3_UNIFIED_MASTER_PROMPT.md)** — основной вход в дальнейшую разработку.
- [Фактические результаты начала N1/N2 и блокеры остальных этапов](docs/S3_MASTER_EXECUTION_2026_11_03.md).
- [Семь этапов S3-N1...N7: цели, зависимости, критерии приёмки и запреты](docs/S3_SEVEN_STAGE_EXECUTION_PLAN.md).
- [Рабочий пошаговый чек-лист этапов N1–N4: provisioning, durable outbox, Wi-Fi owner, Telegram с S3](docs/S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md).
- [Рабочий пошаговый чек-лист этапов N5–N7: Dahua, мониторинг, OTA и безопасность](docs/S3_STAGES_5_7_IMPLEMENTATION_GUIDE.md).

Это план будущей разработки, **не утверждение**, что сетевой мониторинг
на ESP32-S3 реализован или запущен. C3 остаётся отдельным прототипом.

## Автопроверка S3 на Mac (2026-11-03)

- Скрипт: tools/s3_autopilot.py — безопасный offline-прогон 19 host tests и ESP-IDF build.
- Инструкция: tools/S3_AUTOPILOT_README.md.
- Результаты: docs/S3_AUTOPILOT_VERIFICATION.md.
- Режимы чтения состояния ESP32 и TCP-доступности Dahua требуют отдельной явно выбранной цели; eFuse/Flash writes и изменение Dahua отсутствуют.

## S3-N2B1 offline checkpoint codec (2026-11-03)

- [Техническое задание, wire-формат и oracle из 25 сценариев](docs/S3_N2B1_OFFLINE_TECHNICAL_SPEC.md)
- [Исполнительный prompt с явными границами разрешений](docs/S3_N2B1_EXECUTION_PROMPT.md)
- [Фактическая проверка, RED→GREEN дефект и блокеры безопасности](docs/S3_N2B1_OFFLINE_VERIFICATION.md)

S3-N2B1 реализован и проверен только offline: 22 host runner PASS +
ESP-IDF v5.5.6 build PASS = 23/23. Кодек НЕ шифрует и не
аутентифицирует checkpoint; отсутствуют real durable Flash/NVS,
защищённый ключ, retry recovery и power-cut HIL. Прошивка остаётся
диагностической; устройство и Dahua не затрагивались.

## Следующий этап S3-N1B2/N2B2 (план, 2026-11-03)

- [Техническое задание: защищённый storage, AEAD, двухслотовый checkpoint](docs/S3_N1B2_N2B2_TECHNICAL_SPEC.md).
- [Независимый тестовый oracle: 18 N1 + 32 N2 + 12 HIL сценариев](docs/S3_N1B2_N2B2_TEST_ORACLE.md).

**Статус:** документация подготовлена, реализация N1B2/N2B2 не началась.
Нет проверенных device-bound keys, доверенного monotonic floor, secure
Flash/NVS или power-cut HIL. Предварительная реализация допускается только
offline, без изменений C3, S3 app_main, sdkconfig и устройств.

## T-202 — безопасная подготовка read-only авторизации Dahua (2026-11-03)

На Mac собрана отдельная диагностическая утилита `build/t202-readonly-probe`
(игнорируется Git; права 700). Исходник:
`tools/t202_readonly_probe.c`. Она использует уже существующий C RPC2
challenge-response код, только HTTPS с проверкой сертификата и имени,
привязку к одному RFC1918 IPv4 и один запросный цикл без retry.
Никаких Dahua HTTP fallback, auto-delete, сети из ESP32 и
изменений реального регистратора не выполняется.

Безопасная локальная проверка без сети:

```sh
sh tools/build_t202_readonly_probe.sh
build/t202-readonly-probe --dry-run
```

`--dry-run` проверяет лишь синтаксис, а **не доступность HTTPS,
не сертификат и не учётные данные**. Живой `--allow-live` требует
отдельного локального запуска с конкретными hostname/private IPv4/port/
CA PEM после проверки маршрута, наличия HTTPS и минимальных прав
тестового пользователя. Пароль вводится только в терминале Mac,
не в аргументах/чат/Git. Даже успешный RPC2 формат не доказывает
полный список пользователей; baseline остаётся невалидированным.

Документы:
[ТЗ](docs/T202_READONLY_AUTH_HOST_PREFLIGHT_SPEC.md),
[проверки](docs/T202_READONLY_AUTH_HOST_PREFLIGHT_VERIFICATION.md).
Live Dahua авторизация НЕ проверена; для лабораторного
DHI-XVR5104C-S2 HTTP в общей сети остаётся неприемлем без изоляции
и отдельного осознанного разрешения на риск.

## T-202 — preflight первого чтения настоящего Dahua (2026-11-08)

CLI получил режим `--tls-check`: только TLS-handshake с проверкой CA и имени,
без HTTP-запроса и без ввода пароля — первый безопасный шаг к регистратору.
В `--allow-live` вывод теперь содержит стадию отказа, класс ошибки сети,
числовой код Dahua и исход logout (без секретов). Проверено offline: oracle
R01–R22 и M01–M19 (реальный TLS на loopback mock), мутационный контроль.
К настоящему регистратору в этом этапе **не обращались**; модель, firmware,
HTTPS и права учётной записи **не подтверждены**. План L01–L05 и вопросы к
владельцу: [отчёт](docs/T202_DAHUA_REAL_READONLY_PREFLIGHT.md).

```sh
sh firmware/esp32s3/tests/host/run_t202_oracle.sh
sh firmware/esp32s3/tests/host/run_t202_probe_mock_https.sh
```

## S3-AD1 — автономное удаление: офлайн-модель (2026-11-04)

**Автоматическое удаление неразрешённых пользователей — главная целевая
функция Dahua Guard** (PRD FR-11 P0). После однократной защищённой
настройки пользователь не должен подтверждать каждую операцию в Telegram.

Сейчас готова только fail-closed host-only policy model:
`firmware/esp32s3/main/s3_autodelete_model.[ch]`.
Она требует полного доверенного списка, защищает утверждённые
аккаунты и известные системные имена, сверяет два последовательных
снимка, ограничивает число попыток и запрещает любые повторные
намерения после неясного исхода. Публичный gate
`s3_ad_model_production_admitted()` **всегда false**,
никакого сетевого вызова удаления нет.

`sh firmware/esp32s3/tests/host/run_autodelete_model.sh` —
тест только на синтетических данных. Общая S3 offline-сборка PASS,
но реальная Dahua и платы не тестировались для этой функции.
[ТЗ и oracle](docs/S3_AD1_AUTONOMOUS_DELETE_MODEL_SPEC.md);
[отчёт](docs/S3_AD1_AUTONOMOUS_DELETE_HOST_VERIFICATION.md).

Без подтверждённой полноты реального Dahua user-list, модели защищённых
системных аккаунтов, API удаления, аутентифицированного durable journal,
HIL и решения MITM риска HTTP **удаление в производстве заблокировано**.

## S3-TGCM1 — команды Telegram Dahua Guard (2026-11-04)

Разработаны bounded read-only команды владельца
`/start`, `/help`, `/status`, `/users`, `/alerts`, `/mode`,
и безопасный запрос `/pause`. Исходники:
`firmware/esp32s3/main/s3_tg_commands.[ch]`,
`s3_tg_updates_https.[ch]`, `s3_tg_command_worker.[ch]`.
Никаких `/delete`, `/arm`, `/resume`, настройки учётных записей
или включения auto-delete через Telegram пока нет.

`sh firmware/esp32s3/tests/host/run_tg_commands.sh` проверяет
разбор `getUpdates`, private owner identity, HTTPS mock транспорт,
строгое подтверждение `sendMessage`, запрет продвижения offset
при ошибке и safety-pause callback. Проверки только офлайн.
Команды **ещё не доступны в настоящем Telegram-боте**:
нет protected owner provisioning, cursor/NVS и network-owner task
на действующей S3; `app_main` остаётся диагностическим.
Бот-меню `setMyCommands` не регистрировалось и bot token не читался.

[ТЗ и oracle](docs/S3_TGCM1_COMMANDS_SPEC.md).
[Результаты и ограничения](docs/S3_TGCM1_COMMANDS_OFFLINE_VERIFICATION.md).

## S3-TGCM2 — Telegram owner-loop + secure cursor + меню (2026-11-04)

Ветка: `lab/s3-tgcm2-owner-cursor-20261104`.
Изолированный единичный owner-loop `s3_tg_owner_loop.[ch]`
последовательно получает Telegram updates, проверяет сеть/epoch,
декодирует owner commands, подтверждает ответ Bot API и
повышает курсор только после injected durable commit/readback.

`s3_tg_secure_cursor.[ch]` использует **только уже подготовленный**
`guard_sec` NVS, привязывает ID к поколению provisioning и владельцу,
не создаёт ключи и не использует plaintext fallback. Текущие
Secure Boot, Flash Encryption, NVS Encryption **отключены**,
поэтому реальное открытие защищённого хранилища блокируется.
`s3_tg_owner_service_espidf.[ch]` связывает SDK-adapters,
но `app_main` и рабочие ESP32 не изменены.

`s3_tg_bot_menu.[ch]` + `s3_tg_bot_menu_https.[ch]`
подготавливают `setMyCommands` **только для личного чата владельца**;
в настоящем боте меню ещё НЕ установлено. Команды и `/pause`
пока не активированы на физической S3. Настоящие токены
не использовались. Автономный мониторинг/удаление Dahua
остаётся отдельным блокированным этапом до Dahua API/HIL.

[ТЗ](docs/S3_TGCM2_OWNER_CURSOR_SPEC.md);
[результаты](docs/S3_TGCM2_OWNER_CURSOR_OFFLINE_VERIFICATION.md).

## S3-TGCM3 — protected Telegram provisioning preflight (2026-11-04)

`s3_tg_bootstrap_model.[ch]` — тестовая one-shot транзакция:
owner+physical proof **только через внешний verifier**, credential
write/readback → initial cursor seed/readback. При ошибке sticky FAULT,
staging token очищается; `s3_tg_boot_production_admitted()` всегда
false. `s3_tg_secure_owner_store.[ch]` использует только уже защищённую
`guard_sec/tg_owner` NVS, отдельный `s3_tg_secure_cursor_seed_once`
не перезаписывает существующий cursor. При текущей sdkconfig всё
**заблокировано**, никаких секретов не provisioned.

Аппаратный preflight: только USB device file metadata, без serial
open/reset. Для HIL понадобится отдельное разрешение на конкретные
device-affecting операции и отдельная запасная S3.
[ТЗ](docs/S3_TGCM3_PROVISIONING_PRECHECK_SPEC.md),
[результаты](docs/S3_TGCM3_PROVISIONING_PRECHECK_VERIFICATION.md).

## S3-TGCM4 — owner proof core и безопасное boot recovery (2026-11-04)

Офлайн реализованы HMAC challenge-response core, protected-init gate,
owner/cursor/pause load и idempotent stopped-only persistence.
31/31 offline Autopilot PASS; **это не работающий Telegram на ESP32**.
Physical verifier, onboarding coordinator, state authenticity/anti-rollback,
FR-01 socket retirement и аппаратные security/HIL остаются BLOCKED.
app_main diagnostic; настоящие секреты и устройства не затронуты.
[ТЗ](docs/S3_TGCM4_OWNER_RECOVERY_SPEC.md),
[проверки](docs/S3_TGCM4_OWNER_RECOVERY_VERIFICATION.md),
[security review](docs/S3_TGCM4_SECURITY_REVIEW.md),
[план HIL](docs/S3_TGCM4_HIL_PLAN.md).

## S3-TGCM5 — кандидат production-профиля без аппаратных операций (2026-11-05)

Ветка lab/s3-tgcm5-production-profile-offline-20261105. Созданы документы
по ролям заводских ключей и OTA, кандидат разделов для 16 MiB и офлайн-валидатор.
Кандидат НЕ подключён к sdkconfig или CMake; app_main остаётся
диагностическим, production BLOCKED. Даже для корректной структуры
валидатор возвращает STRUCTURE_VALID / RELEASE_BLOCKED и не обращается
к устройству. Подробности: docs/S3_TGCM5_PRODUCTION_PROFILE_SPEC.md,
docs/S3_TGCM5_KEY_OTA_ARCHITECTURE.md,
docs/S3_TGCM5_VERIFICATION_20261105.md.

## S3-TGCM6 — factory trust/floor: host-only model (2026-11-05)

Документация и шаблон factory key roles подготовлены без назначения физических
eFuse блоков. Проверка не разрешает burn, release или network.
Модель сравнивает authenticated snapshot generation с mock external floor
и показывает уязвимость при откате обоих источников. Это НЕ реализация
криптографического канала, trusted floor или защищённой NVS.
Production BLOCKED. [ТЗ](docs/S3_TGCM6_FACTORY_TRUST_SPEC.md),
[ADR](docs/S3_TGCM6_FLOOR_RECOVERY_ADR.md),
[oracle](docs/S3_TGCM6_TEST_ORACLE.md),
[отчёт](docs/S3_TGCM6_VERIFICATION_20261105.md).

## TGCM9 — модель восстановления после отключения питания (2026-11-05)

Host-only TGCM9 сохранена в `tools/tgcm9_power_cut_model.py`, тесты в
`tools/test_tgcm9_power_cut_model.py`. На Mac проверены 32/32 TGCM9,
общая Python-регрессия 185/185, TGCM4 recovery sanitizers и диагностическая
ESP-IDF сборка. 168 синтетических fault cases без нарушений политики STOPPED,
NO_POLL, NO_DELETE, NO_ACK, RELEASE_BLOCKED. Исправлены две ошибки обработки
некорректных данных; нет реализации доверенного floor/NVS или device-HIL.
[Отчёт](docs/S3_TGCM9_MAC_VERIFICATION_20261105.md).

## S3-TGCM10 — контракт HMAC receipt (2026-11-05)

Синтетический свидетель свежести реализован только в host Python:
tools/tgcm10_mock_receipt.py и tools/test_tgcm10_mock_receipt.py.
Сверка digest/context/challenge/counter/HMAC не является аппаратной
аттестацией или anti-rollback. Даже MODEL_MATCH всегда STOPPED;
production, network/ACK/delete запрещены. 46/46 host tests,
общая регрессия 231/231, TGCM4 recovery sanitizers и диагностическая
ESP-IDF сборка пройдены. TGCM10 не включён в app_main.
[ТЗ](docs/S3_TGCM10_RECEIPT_CONTRACT_SPEC.md),
[oracle](docs/S3_TGCM10_RECEIPT_TEST_ORACLE.md),
[отчёт](docs/S3_TGCM10_VERIFICATION_20261105.md).

## NP-03 — offline HTTP SDK handle lifecycle (2026-11-05)

Новый изолированный эксперимент находится в `experiments/np03/`.
[Техническое задание](experiments/np03/SPEC.md), [oracle](experiments/np03/tests/ORACLE.md),
[фактический отчёт](docs/NP03_SDK_LIFETIME_HOST_VERIFICATION_20261105.md).
Host-mock lifecycle и ESP-IDF v5.5.6 compile-only PASS; код не подключён
к S3 app_main, настоящие TCP/TLS и HIL не выполнялись, production BLOCKED.


## NP-04 — host-only очередь owner и mock task witnesses (2026-11-05)

Отдельный эксперимент `experiments/np04/`: ограниченная SPSC-очередь
на 8 событий, sticky WIFI_LOST/OVERFLOW/FAULT, mock-проверки
worker join/callback quiescence. ТЗ/oracle зафиксированы до кода.
Host sanitizer/pthread stress и независимый ESP-IDF compile-only PASS,
но FreeRTOS worker, реальные TCP/TLS и устройство НЕ проверялись.
[Спецификация](experiments/np04/SPEC.md),
[oracle](experiments/np04/tests/ORACLE.md),
[отчёт](docs/NP04_SPSC_OWNER_QUEUE_HOST_VERIFICATION_20261105.md).
Production BLOCKED.


## NP-05 — статическая FreeRTOS MPSC mailbox (2026-11-05)

Создан изолированный `experiments/np05/`: несколько task-producers
передают события через статическую очередь, единственный owner
переносит их в NP-04 SPSC. Очередь и sticky overflow/loss/fault
проверены host mock и compile-only ESP-IDF v5.5.6, включая
4 pthread-producers и 12 000 контролируемых сообщений.
Настоящие FreeRTOS tasks, остановка TCP/TLS и HIL НЕ проверены.
[Спецификация](experiments/np05/SPEC.md),
[oracle](experiments/np05/tests/ORACLE.md),
[отчёт](docs/NP05_FREERTOS_MPSC_MAILBOX_VERIFICATION_20261105.md).
Production BLOCKED.


## NP-06 — эксперимент с безопасной точкой FreeRTOS worker (2026-11-05)

В `experiments/np06/` добавлены одноразовый контракт lifecycle,
атомарный STOP/refcount барьер для callbacks, mock platform witnesses,
ограниченный дедлайн с учётом переполнения tick и статический
FreeRTOS worker. Host тесты PASS и отдельная ESP-IDF v5.5.6 compile-only
сборка PASS. Настоящее завершение FreeRTOS task, отмена TCP/TLS и
callback deregistration на плате НЕ доказаны; `app_main` не менялся.
[ТЗ](experiments/np06/SPEC.md), [oracle](experiments/np06/tests/ORACLE.md),
[отчёт](docs/NP06_WORKER_LIFETIME_HOST_VERIFICATION_20261105.md).
Production BLOCKED.


## NP-07 — release evidence и fault-injection (2026-11-05)

Изолированная лабораторная модель в `experiments/np07/` раздельно
учитывает результаты `esp_http_client_close`/cleanup,
завершение NP-03 операции, NP-06 STOP/PARKED,
event-handler unregister и независимое callback drain.
NP-07 не подтверждает реальный FreeRTOS task exit или сетевой
TCP/TLS drain. Host fault-injection PASS, отдельная ESP-IDF v5.5.6
compile/link PASS; NP-07 не подключён к S3 `app_main`.
[ТЗ](experiments/np07/SPEC.md),
[oracle](experiments/np07/tests/ORACLE.md),
[отчёт](docs/NP07_RESOURCE_RELEASE_PROOF_VERIFICATION_20261105.md).
PRODUCTION BLOCKED.


## NP-08 — owned event loop и STOP-barrier producer (2026-11-05)

В `experiments/np08/` исследован отдельный пользовательский
ESP-IDF event loop без dedicated task, с единственным owner
`esp_event_loop_run` и атомарным producer lease/STOP.
Host-model L01–L34 + R40–R44 PASS; негативные мутации обнаружены;
реальные заголовки ESP-IDF v5.5.6 скомпилированы в независимой
inert S3 цели. Внешние producer, реальный FreeRTOS callback drain,
TCP/TLS и аппаратная работа не проверялись. `app_main` не изменён.
[ТЗ](experiments/np08/SPEC.md), [oracle](experiments/np08/tests/ORACLE.md),
[отчёт](docs/NP08_PRIVATE_LOOP_QUIESCENCE_VERIFICATION_20261105.md).
PRODUCTION BLOCKED.


## NP-09 — безопасная подготовка HIL, без прошивки (2026-11-06)

В `experiments/np09/` созданы независимая HIL-цель
ESP-IDF v5.5.6 с `CONFIG_NP09_HIL_AUTORUN=n` по умолчанию,
синтетический C event-loop test candidate, строгий
host-валидатор serial transcript и fault-injection тесты.
Host: 24 schema cases + 4 mutations + реальный C генератор
лога на mock SDK и 9 негативных режимов PASS.
Изолированная S3 сборка с autorun=n и отдельная
**compile-only** сборка с autorun=y PASS; никакой firmware
на устройство не записывался. Настоящие HIL H01–H13
остаются NOT RUN; release и auto-delete BLOCKED.
[ТЗ](experiments/np09/SPEC.md),
[oracle](experiments/np09/tests/ORACLE.md),
[план HIL](docs/NP09_HIL_TEST_PLAN_20261106.md),
[отчёт](docs/NP09_HIL_PREFLIGHT_VERIFICATION_20261106.md).

## NP-09/H03 — поздняя FreeRTOS producer после STOP (2026-11-07)

Отдельный compile-only по умолчанию H03-кандидат создан в
`experiments/np09/`. Host-тесты и ESP-IDF v5.5.6 сборки PASS.
В одном разрешённом аппаратном HIL-прогоне на ESP32-S3
реальная статическая FreeRTOS producer task получила
`NP08_BLOCKED` после STOP и после RETIRED; callback был
ровно один, 10/10 ожидаемых serial-кадров.
После испытания **заводская диагностическая прошивка восстановлена
и полностью проверена для factory app 1MiB**, non-app 64KiB
побайтово совпали с preflash. Никаких eFuse/Flash security/NVS
операций и реального TCP/TLS не было.

Ограниченная H03 проверка не доказывает полную quiescence
произвольных external callbacks или worker join; **production BLOCKED**.
[Отчёт H03](docs/NP09_H03_LATE_PRODUCER_VERIFICATION_20261107.md).

## NP-09/H04 — четырёхпроизводительский SMP preflight (2026-11-07)

В лабораторной ветке `lab/np09-h04-smp-producers-20261107`
подтверждён один bounded H04 HIL на ESP32-S3:
4 статические FreeRTOS tasks, два ядра, 8 волн,
32 успешных post/callback, 4 отклонения после STOP.
H04 host/regression/SDK builds PASS. После лабораторного
испытания исходный factory app 1MiB восстановлен
write+verify, non-app 64KiB совпали с preflash, UART вновь
подтвердил диагностическую прошивку. Три предыдущих H04
аппаратных FAIL **не скрыты**; причины исправлялись по
независимым oracle до повторов. H05–H11 и реальный TCP/TLS
не выполнены, **production BLOCKED**.
[Подробный H04 отчёт](docs/NP09_H04_DEVICE_VERIFICATION_20261107.md).

## NP-09/H05 — безопасный SDK teardown (2026-11-07)

В экспериментальном NP08 обнаружена и исправлена
проверяемая гонка `phase/leases`, которая при
одном чередовании потоков разрешала SDK unregister
после публикации ошибки producer. Host-модель
до исправления FAIL, после исправления PASS;
11 pthread schedules, 2 negative mutations,
NP01–NP08 и H02–H04, TGCM 212 и S3 Autopilot 30
пройдены. На ESP32-S3 в H05 ничего не записывалось.
**H05 HOST VERIFIED; H05 BOUNDED HIL PASS (один прогон, success-путь, 2026-11-08); restore Flash 0x0..0xFFFFF подтверждён readback; PRODUCTION BLOCKED.** [Независимый аудит](docs/NP09_H05_INDEPENDENT_AUDIT_20261108.md).
[Фактический отчёт H05](docs/NP09_H05_HELD_SDK_VERIFICATION_20261107.md).
