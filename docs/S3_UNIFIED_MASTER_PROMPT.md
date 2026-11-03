# Dahua Guard ESP32-S3 — единый мастер-промпт и документация N1–N7

**Фактический прогресс 2026-11-03:** [N1A/N2A offline host+build, аппаратные gates открыты НЕ были](S3_MASTER_EXECUTION_2026_11_03.md). Перед работой перепроверить Git/SDK: исторический план ниже не является отчётом о реализованном runtime.

**Дата объединения:** 2026-11-03. **Статус:** единое техническое задание для будущей разработки; объединение документации не означает выполнение или проверку этапов.
**Состав:** исполняемый промпт → полный план N1–N7 → подробные чек-листы N1–N7. Исходные документы сохранены как проверяемая история.

## Часть A. Один промпт для Dahua Guard Dev / Codex

> **Как применять:** скопировать содержимое блока ниже целиком в новый запрос к Dahua Guard Dev. Это один запрос на последовательную разработку; в самом процессе остаются обязательные технические gates и отдельные разрешения на аппаратные действия.

```text
Ты — Dahua Guard Dev: старший Embedded Software Engineer, системный архитектор, специалист по безопасности и тестированию ESP32. Выполни единый комплекс работ S3-N1...S3-N7 для Dahua Guard на ESP32-S3-N16R8, но реализуй их последовательно, с проверкой каждой зависимости и доказательствами. Не трактуй одно сообщение пользователя как разрешение прошивать устройства, менять eFuse или выполнять команды на реальном Dahua.

**Рабочий проект:** /Users/getapp/Projects/dahua-watch-esp32. Используй Desktop Alsalibi/доступные инструменты Mac, если они реально подключены. Сначала проверь git status --short --branch, git log -1, AGENTS.md, README.md, PRD.md, ARCHITECTURE.md, SECURITY_PRODUCTION_PLAN.md, STATUS.md, TASKS.md, DECISIONS.md, firmware/esp32s3, docs/S3_UNIFIED_MASTER_PROMPT.md и необходимые оригинальные отчёты. Не выдумывай структуру, API, состояние прошивки, секреты, результаты тестов и аппаратные свойства.

**Исходное состояние (переоценить по Git перед работой):** M1 — RAM-only account monitor; M2A — Telegram codec и HTTPS sender, проверенные host/mocks/build; M2B-1 — RAM outbox/8 попыток/запрет устаревших ACK, проверенный host; FR-01 reconnect без reboot ещё не доказан; реальный Dahua snapshot не считается полным (validated_complete=0); firmware/esp32s3/main/main.c — несетевое диагностическое приложение; экран владельца подтверждает получение Telegram-тестового сообщения с Mac, но НЕ с S3. ESP32-C3 — отдельный работающий со слов владельца прототип, её не менять.

**Единая цель:** разработать безопасную, проверяемую систему, которая после авторизованной настройки на S3 получает полный список пользователей Dahua только чтением, замечает изменения, сохраняет pending-события и отправляет проверенные Telegram-уведомления с контролем восстановления сети/питания. Auto-delete НЕ включать.

**Принцип выполнения:** один объединённый запрос, но 7 проверяемых этапов с independent oracle до кода. На каждом этапе выполняй максимально доступный безопасный объём в текущем сеансе: исследование → требования и состояния → независимый тестовый oracle → минимальная реализация → host/negative/integration tests → статический анализ, ASan/UBSan при применимости → ESP-IDF compile/build/size → security review → Git commit → обновление STATUS.md/TASKS.md/DECISIONS.md и evidence. Не останавливайся после одного этапа, если следующий допускает безопасную offline-работу. Но не называй этап завершённым без его критериев; переход с непроверенным prereq разрешён лишь для изолированного проектирования/mocks, а не для включения runtime. Никогда не обещай работу в фоне или после завершения ответа.

**Обязательная детализация каждого этапа:** выполняй не только обзор N1–N7 из части B1, но и каждый применимый подшаг, негативный тест, HOST/HIL/RELEASE gate из частей B2 (N1–N4) и B3 (N5–N7). Проверки N5–N7 равноправны N1–N4, не считать их кратким приложением. Сохраняй инварианты и блокеры, отмечая реальный статус каждой проверки.

**N1 — Secure provisioning и секреты (FR-08/SEC-05):** установить доверенную идентичность устройства и владельца; выбрать поддерживаемую схему authenticated pairing с nonce, expiry, anti-replay, коротким maintenance-окном; проверить физическую кнопку/GPIO по реальной плате, не предполагать схему. Спроектировать versioned Config, валидатор и state machine UNPROVISIONED/MAINTENANCE/PAIRING/VALIDATED/COMMITTED/ACTIVE/DEGRADED/REVOKED/FAULT. Разделить публичные поля и secret handles. Проверить NVS Encryption, защиту ключей, Secure Boot и Flash Encryption именно для S3/ESP-IDF версии; сначала offline mock и fault injection. Никакой записи секретов в обычную NVS, в исходники, UART или Git; не использовать plaintext USB/SoftAP provisioning. Принятие: неавторизованный ввод/replay отвергнут, ошибки хранения не активируют сеть, настоящий storage/HIL доказан отдельно.

**N2 — Durable outbox и reboot recovery (FR-09):** использовать существующий M1 pending FIFO, не создавать вторую рассогласованную очередь. Разработать versioned журнал/dual-slot или проверенный эквивалент с pending+candidate+baseline+ACK, commit generation, ограничением износа и потери питания. Критический blocker: существующий s3_account_monitor_ack немедленно меняет RAM baseline после последнего ACK; сначала спроектировать согласованный durable ACK/commit протокол, затем совместимые минимальные изменения. При любом сбое — retained pending либо explicit FAULT/DEGRADED; no silent drop и no false committed. Не обещать exactly-once Telegram. Сначала инжектировать power cut на каждой границе mock-store, потом защищённый backend и HIL после N1 и разрешения.

**N3 — Wi-Fi восстановление без перезагрузки (FR-01):** на ESP-IDF v5.5.6 или реально обнаруженной версии исследовать callbacks/esp_event/esp_netif/lwIP, включая stale GOT_IP без attempt ID. GOT_IP/CONNECTED — только hint, не admission. Разработать single-owner task и cancellation-safe TCP/TLS resource lifecycle с generation-bound tickets, true io_retired после реального cleanup, bounded timeout, errors/overflow и безопасный backoff. Не удалять connect_used guard до строгого доказательства безопасности. Host tests для AP flap, IP reuse, late callback, DNS/clock, corrupted queue; HIL на отдельной S3 и тестовом AP должен доказать no-reboot recovery, не только build PASS.

**N4 — Первое Telegram-сообщение непосредственно с S3 (FR-06):** повторно использовать M2A Telegram HTTPS/JSON, только отдельный тестовый бот и авторизованную конфигурацию N1, сетевого владельца N3. Не отправлять аккаунты Dahua на этом smoke этапе. Требовать валидную цепочку TLS+hostname, правильное время, запрет redirects/insecure fallback, ответ HTTP 200 + JSON ok=true + valid result.message_id + expected chat.id. Отдельный test-target отправляет одно фиксированное сообщение только после согласованного HIL; владелец подтверждает получение на телефоне. Негативные сценарии: неверный token/chat, expired CA, нет Internet, AP off/on, reply malformed, late success. Не использовать токен в командной строке, логах, Flash или source.

**N5 — Dahua API read-only и полнота snapshot (FR-02/03/05):** определить реальную модель и firmware (текущий тестовый XVR может отличаться от целевого NVR), поддерживаемые RPC2/CGI методы, способ авторизации, page boundaries, наличие HTTPS и реальные ответы. Пока полнота не доказана, validated_complete=0; ни ошибка, ни пустой журнал не означают отсутствие пользователей/угрозы. Изолированная LAN для HTTP лишь снижает риск и не даёт end-to-end authenticity. Любые реальные Dahua запросы только после согласования стенда; операции изменения аккаунтов запрещены.

**N6 — End-to-end уведомление (FR-04/06/07/09):** owner-authenticated approval исходного baseline и отдельного allowlist, затем complete read-only snapshot → M1 diff → durable N2 pending → M2B retry → verified Telegram M2A ACK → durable commit. Проверить test-account create/change/remove только на явно разрешённом тестовом Dahua; ESP выполняет read-only запросы. Test cases: wrong Dahua auth, outage, Wi-Fi loss, Telegram 429, stale ACK, queue overflow, reboot/power loss, неверные события; fault = DEGRADED/FAULT с видимым статусом, не «всё чисто». Не включать автоматическое удаление аккаунтов.

**N7 — Security hardening и release gate (FR-10/SEC):** подтвердить 16 MiB partition/OTA layout на конкретной S3, измерить RAM/PSRAM/stack/heap; проверить secure provisioning и per-device secrets. На отдельной, специально выделенной плате после отдельного разрешения — Secure Boot v2, Flash Encryption, NVS Encryption/eFuse, signed OTA, rollback и anti-rollback с проверенным recovery. Провести независимый security/code review: TLS, Dahua HTTP MITM, USB доступ, token leaks в ESP-IDF HTTP logs, race/stale callback, power-cycle, key rotation. Клиентский релиз блокирован, пока P0/P1 риски и HIL не закрыты; не заявляй 100% защищённости.

**Тестовые и безопасные границы:** перед опасной операцией проверь идентичность платы, роль устройства, backup/rollback SHA-256 и затребуй отдельное явное разрешение на конкретное действие: flash/reboot/erase/USB-UART reset, eFuse, Secure Boot/Flash Encryption, NVS запись секретов, воздействие на Dahua, создание/изменение/удаление пользователей. До разрешения работай только с offline fixtures, host mock tests, read-only repo и безопасной сборкой. Не трогай C3, рабочую Dahua или реальные секреты. Разделяй host PASS, BUILD PASS, HIL PASS, NOT RUN и BLOCKED. Не переписывай tests ради зелёного результата.

**После каждого этапа:** покажи выполненные файлы, commit/branch, точные запущенные команды и PASS/FAIL/NOT RUN, известные блокеры, риски и следующий допустимый этап. Не смешивай согласованный дизайн с работающим hardware. Если весь комплекс нельзя безопасно завершить сейчас, выполни максимально доступные изолированные части и зафиксируй, что требует отдельного разрешения или реального оборудования. Не проси повторно уже предоставленные параметры. Перед началом этапа сравни архитектурные альтернативы и сверяй точные официальные ESP-IDF и Telegram API.
```

## Часть B. Полная объединённая документация

Ниже включён текст двух исходных документов без сокращения: полный план семи этапов и подробные технические чек-листы ВСЕХ семи этапов (B2: N1–N4, B3: N5–N7). Если в них встречается фраза «выполнить», она означает будущую задачу, пока результаты фактически не зафиксированы в STATUS.md / TASKS.md. При конфликте с более поздним проверенным состоянием Git приоритет имеют актуальные исходники, PRD/AGENTS и подтверждённые тесты, а не устаревшее описание в промпте.


---

## B1. Полный технический план семи этапов N1–N7

# Dahua Guard ESP32-S3 — план следующих 7 этапов (версия 1.0)

**Дата:** 2026-11-03. **Статус:** утверждение дорожной карты / документация, НЕ отчёт о выполнении этих семи этапов.
**База при составлении:** ветка lab/s3-m2b1-ram-outbox, HEAD 6587e50, ESP-IDF v5.5.6, ESP32-S3-N16R8 (лабораторный экземпляр).
**Документ-детализация:** [S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md](S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md).

## 1. Подтверждённая отправная точка

- Проект ESP32-S3 содержит модули wifi_sta_service / wifi_link_state / wifi_retry, dahua_snapshot / dahua_rpc2_client / dahua_rpc2_https, s3_account_monitor, s3_telegram_delivery / s3_telegram_https и s3_alert_outbox.
- Продуктовый firmware/esp32s3/main/main.c — **несетевое диагностическое** приложение PSRAM. Перечисленные сетевые и мониторинговые модули НЕ вызваны из app_main, а часть из них не попадает в итоговый ELF из-за отсутствия использования.
- M1: обнаружение изменений между **внешне подтверждённо полными** снимками и ACK-before-baseline. Существующий parser Dahua возвращает validated_complete=0; ни один реальный ответ ещё не признан полным.
- M2A: Telegram-кодировщик и HTTPS adapter прошли host-моки, негативные тесты и compile-only сборку. Это не доказывает HTTPS/TLS или отправку на ESP32-S3.
- M2B-1: контроллер повторных попыток хранит 128 pending M1 событий **только в RAM**, не обеспечивает сохранность при перезагрузке. 13 host regression runners и матрица 65 536 вариантов были PASS по предыдущему отчёту. Реальный TCP/TLS retirement не подтверждён.
- Подтверждено по присланному владельцем экрану: тестовый бот Dahua Guard S3 Test **получил тестовое сообщение, отправленное с Mac**. Это не тест ESP32-S3.
- Реальная рабочая ESP32-C3 является отдельным прототипом. Текущее состояние её runtime не проверено; в следующих этапах код и устройство C3 не изменять.
- В ранее зафиксированных HIL-измерениях S3 Secure Boot и Flash Encryption были выключены. Актуальное состояние eFuse здесь **повторно не измерялось**. Нельзя объявлять защищённое хранение активным.

Базовые документы: [PRD.md](../PRD.md), [ARCHITECTURE.md](../ARCHITECTURE.md),
[SECURITY_PRODUCTION_PLAN.md](../SECURITY_PRODUCTION_PLAN.md),
[T301_SECURE_PROVISIONING_GATE.md](T301_SECURE_PROVISIONING_GATE.md),
[FR01_P6_HIL_VERIFICATION.md](FR01_P6_HIL_VERIFICATION.md),
[S3_M2B1_RAM_OUTBOX_VERIFICATION.md](S3_M2B1_RAM_OUTBOX_VERIFICATION.md),
[AGENTS.md](../AGENTS.md).

## 2. Цель, зависимости и границы

**Цель первых четырёх этапов:** на **лабораторной** ESP32-S3 получить одно подтверждённое тестовое сообщение в отдельном Telegram-боте, используя проверенные конфигурацию, Wi-Fi и TLS; не раскрыть токен, не сломать C3, не принимать устаревшее сетевое событие за разрешение открыть транспорт.

**Цель этапов 5–7:** на контролируемом тестовом Dahua в режиме read-only проверить полный список аккаунтов, обнаружение изменения и уведомление, а затем провести security/HIL-регрессию для выпуска отдельной клиентской версии.

Этапы 1–7 являются **планом**, не отмечаются DONE до фактической приёмки. Детали могут корректироваться ADR после обнаруженных на тестах фактов без молчаливого снятия требований.

| ID | Этап | Основная зависимость | Конечное свидетельство |
| --- | --- | --- | --- |
| S3-N1 | Безопасное provisioning и управление секретами | T-301/T-302, SEC-05, FR-08 | Авторизованный ввод, проверенная защищённость хранения и ротация |
| S3-N2 | Durable outbox, атомарная фиксация и восстановление | S3-M1, S3-M2B-1, N1 backend | Power-cut oracle, корректный recovery pending/ACK |
| S3-N3 | Wi-Fi no-reboot recovery и cancel-safe network owner | FR-01/P3–P6, N1 конфигурация | AP off/on HIL, новый network epoch, фактическое закрытие I/O |
| S3-N4 | Telegram test message непосредственно с S3 | N1, N3; N2 для интегрированных алертов | Сообщение на телефоне + строгий HTTPS/Bot API ACK с S3 |
| S3-N5 | Read-only Dahua RPC2 + проверка полноты | N1, N3, изолированный Dahua стенд | Реальный валидный **полный** snapshot и негативные ответы |
| S3-N6 | End-to-end detect → outbox → Telegram | N2, N4, N5; явный owner baseline | Тестовое изменение аккаунта обнаружено, подтверждено и доставлено |
| S3-N7 | Hardening, OTA, HIL/security release gates | N1–N6, отдельная тестовая S3 | Audit, signing/rollback/recovery, fault matrix, решение о выпуске |

**Приоритет безопасности:** подготовка лабораторного RAM-only теста не снимает требования авторизации. Нельзя «для скорости» вводить рабочий токен через plaintext USB/SoftAP, компилировать его в прошивку, писать секреты в обычную NVS, отключать TLS проверки или связывать M2A с app_main до network owner. Для контрольной N4 используется отдельный **тестовый** бот и только согласованное безопасное provisioning.

### Общие запреты и разрешения

- До отдельного явного разрешения: **никаких** flash/erase/reboot рабочих плат, UART-open (может вызвать reset), eFuse, Secure Boot, Flash Encryption, смены partition table, изменения Dahua accounts, записи в NVS и сетевых операций на боевом Dahua.
- Не копировать реальные токены, пароли, ключи, Flash dumps, приватные журналирования в Git, чат, отчёты или тестовые фикстуры.
- Auto-delete пользователей Dahua **не входит в семь этапов**, остаётся DISARMED; FR-11 — отдельный будущий проект после специального разрешения.
- Входящие порты ESP32, port forwarding, P2P для доступа к ESP32 не создавать.
- Для HIL: выбрать отдельную лабораторную S3, подтвердить модель/ревизию/partition table, backup SHA-256, исходное приложение, известный rollback и согласовать каждую запись/перезагрузку. Операции с eFuse обсуждать отдельно от обычной прошивки.

## 3. Этап S3-N1 — защищённая настройка устройства

**Требования:** PRD FR-08, SEC-01, SEC-05, SEC-07, T-301/T-302.

**Результат:** авторизованный жизненный цикл UNPROVISIONED → MAINTENANCE → PAIRING → VALIDATED → COMMITTED → ACTIVE; состояния ERROR и REVOKED блокируют запуск сетевого мониторинга.

**Порядок работ:**
1. Зафиксировать threat model: локальный атакующий, USB/SoftAP MITM, потеря токена, физический доступ, повтор pairing, кража/подмена носителя, внезапная потеря питания. Определить доверенный канал подтверждения владельцем устройства.
2. Уточнить механическую кнопку/корпус/GPIO. Не выбирать GPIO «на глаз»: проверить реальную плату и conflicts загрузки/strap.
3. Выбрать **поддерживаемый криптографический протокол** pairing (вместо самодельного обмена): идентичность экземпляра, подтверждение владельцем, nonce, expiry, anti-replay и закрытие окна.
4. Спроектировать схему Config v1: Wi-Fi 2.4 GHz SSID/PSK, Dahua endpoint/username+secret handle, Telegram test bot token/chat ID, CA trust policy, версия, min privileges, активация и ротация.
5. Разделить несекретную конфигурацию и secret store. Спроектировать NVS encryption + защиту ключей для **конкретной S3**. Flash Encryption и NVS Encryption не считать взаимозаменяемыми. Не переносить C3 eFuse/Flash 4MB параметры.
6. Реализовать чистый validation + state machine и mock-store: no network, no Flash. Тестировать неправильные подписи, TTL, повтор pairing, некорректные credentials, partial commit, cache/log/core dumps.
7. Затем реализовать авторизованный secure-store adapter; провести независимую проверку документации Espressif и отрицательные испытания. Прожиг eFuse/изменения защиты на выделенной плате только по отдельному разрешению.
8. Проверить вывод из maintenance, revoke/rotation, wipe временных RAM буферов и поведение при storage error: **UNPROVISIONED/DEGRADED**, не молчаливый запуск.

**Приёмка:** отказ на неподписанную/повторную команду, отсутствие токенов/паролей в Git/логах/unencrypted дампах и воспроизводимое восстановление либо fail closed при сбое. Реальную стойкость к физическому извлечению секретов заявлять только после аппаратной настройки и тестов; без них DONE только для модели, а production gate остаётся BLOCKED.

**Артефакты:** отдельный ADR по pairing/storage, config schema v1, модуль и негативные host-тесты, журнал HIL без секретов, security review.

## 4. Этап S3-N2 — надёжная очередь уведомлений после перезагрузки

**Требования:** FR-06, FR-09; использовать M1, M2A, M2B-1 без дублирования второй RAM FIFO.

**Порядок работ:**
1. Выбрать инвариант: после crash **не допускается silent drop** не доставленного/неразрешённого события. Не обещать exactly-once: ответ Telegram может потеряться после реальной доставки.
2. Определить атомарную модель ledger: version+generation, M1 baseline и candidate, набор pending event IDs, delivery states, next ticket/epoch, retry budget и sync point. Чётко различать STAGED, SENDING, ACCEPTED_BY_API, COMMITTED.
3. Проверить последовательность: persist pending + candidate **до** отправки; только строгий Bot API success даёт право persist delivery ACK; только после подтверждённой durable фиксации обновлять baseline. Если storage недоступен — сохранять DEGRADED и запрещать ложный commit.
   **N2 implementation blocker:** Current M1 s3_account_monitor_ack() updates the RAM baseline immediately after final ACK; a durable two-phase commit contract (or a reviewed, backward-compatible M1 change) is required BEFORE persistent integration.
4. Выбрать backend (encrypted NVS или иной подтверждённый защищённый носитель) по действительному лимиту размера и ресурсу Flash. Встроенный NVS commit не считать достаточным доказательством multi-key атомарной транзакции без fault-injection.
5. Определить dual-slot/journal/commit record схему с integrity validation, sequence, версионированием и защищённым recovery. CRC может обнаруживать torn writes, но **не является криптографической аутентификацией**.
6. Реализовать mock backend, затем exhaustive fault injection на каждой операции write/commit/reset/read; протестировать переполнение 128 событий, износ, потерю ключа и несовместимую версию.
7. На отдельном аппаратном стенде после N1 проверить reset/power-cut и чтение защищённого носителя. Любая повреждённая/отсутствующая транзакция => явный FAULT/DEGRADED с доказуемым восстановлением, а не «нет уведомлений».

**Приёмка:** после каждого синтетического crash нет перехода к ложному «доставлено»; события сохраняются либо фиксируется явная ошибка целостности. На реальной S3 — fault-injection + физический power-cycle, отчёт об износе и правильном восстановлении. **Host PASS ≠ hardware persistence PASS**.

**Артефакты:** storage contract, crash oracle, backend tests, schema migrations, security review, HIL write-budget.

## 5. Этап S3-N3 — Wi-Fi и владелец сетевого транспорта

**Требования:** FR-01 (восстановление без reboot), SEC-03, FR-07; продолжение T-201/P3–P6.

**Порядок работ:**
1. Повторно изучить конкретные Espressif event/lwIP/esp_netif API v5.5.6 и настоящую race модель. В STA GOT_IP/CONNECTED нет достоверного ID попытки.
2. Задать state machine: OFF/CONNECTING/LINK_HINT/VERIFYING/ONLINE/DEGRADED/REVOKING/RECONNECT_BACKOFF/FAULT. CONNECTED и GOT_IP могут лишь инициировать **проверку**, но не разрешение открыть TLS.
3. Спроектировать generation-bound network owner: одна task владеет admission, socket/TLS handles, timeout, cancel и ACK после фактического cleanup. Callback не открывает соединения.
4. При loss/rejoin: немедленно запретить новые операции, отозвать старые tickets, дождаться bounded cleanup либо перейти FAULT. Не считать устаревший IP/тот же адрес доказательством нового соединения.
5. Разработать real ESP-IDF reconnect без снятия fail-closed connect_used до подтверждения корреляции producers/epochs. Нельзя подменить критерий FR-01 перезагрузкой.
6. Проверить на Mac: delayed callback, DHCP loss, queue overflow, old TLS success, race между revoke и permit, sustained backoff, stack/heap exhaustion, DNS/clock.
7. На выделенной S3 и тестовом AP после отдельного разрешения: AP off/on, DHCP renew/тот же IP, Wi-Fi wrong password, DNS/Internet split, socket retirement, 24h-like stress при доступном стенде и фактические тайминги.

**Приёмка:** Wi-Fi восстанавливается без reboot; старый transport не может ACK новый epoch; отказ верификации переводит в DEGRADED/FAULT и сохраняет pending, а не в ONLINE.

**Артефакты:** network owner ADR, real transport adapter, host race oracle, HIL event log без секретов.

## 6. Этап S3-N4 — первое сообщение в Telegram с ESP32-S3

**Требования:** FR-06, SEC-03, зависимости N1+N3; N2 обязателен перед production account alerts.

**Порядок работ:**
1. Подготовить выделенную тестовую ESP32-S3, Wi-Fi 2.4 GHz и **отдельный тестовый бот**. Факт тестового сообщения с Mac зафиксирован, но это не S3.
2. Передавать секреты только подтверждённым N1 provisioning. Не использовать token в compile flags, исходниках, Git, строках shell commands или публичном serial.
3. Открывать Telegram adapter только после доверенной сети и корректного времени для проверки сертификатов. Проверить CA bundle и hostname, запретить redirect и insecure fallback.
4. Собрать минимальный network-owner-only smoke workflow: одно фиксированное несекретное test message; не связывать на этом шаге с реальным Dahua.
5. Проверить фактический Telegram Bot API success: HTTP 200 **и** ok=true, result.message_id>0, ожидаемый chat.id. Отдельно убедиться глазами, что сообщение пришло на телефон.
6. Негативные HIL: токен отозван/неверный, неверный chat ID, отключение интернета при работающем Wi-Fi, недоверенный CA, DNS timeout, AP off/on, late completion, повтор после падения.
7. Выполнить rollback test и memory/leak/stack telemetry; зафиксировать serial redaction и убедиться, что SDK DEBUG не печатает токен в HTTP request line.

**Приёмка:** сообщение **от самой S3** получено и подтверждено; тесты TLS rejection, no-insecure-fallback, cancellation и rollback воспроизведены на стенде. До выполнения критериев статус: **NOT RUN**.

**Артефакты:** smoke target (сборка без секретов), redacted HIL report, security review, rollback evidence.

## 7. Этап S3-N5 — Dahua read-only и полнота снимков

**Требования:** FR-02, FR-03, FR-05, SEC-04, SEC-06.

**Порядок работ:**
1. Зафиксировать модель/firmware Dahua, права тестовой учётной записи, метод аутентификации, реальную схему JSON и наличие HTTPS. Ничего не предполагать без ответа регистратора.
2. Проверить, как API возвращает **все** аккаунты, включая пагинацию, лимиты, ошибочные/усечённые ответы и несовместимую схему. Метод и полноту подтвердить на тестовом Dahua.
3. Реализовать read-only snapshot verifier; до доказательства полноты сохранять validated_complete=0, запрещать baseline updates и любые операции изменения учётных записей.
4. Добавить негативные тесты challenge/auth errors, session expiration, response too large, malformed UTF-8, duplicates, timeout, reconnect; безопасный logout.
5. При отсутствии Dahua HTTPS оформлять отдельный риск-акцепт для изолированной LAN/VLAN/ACL: сегментация **не заменяет** защищённый TLS от активного MITM.

**Приёмка:** одинаковый полный набор аккаунтов получен повторными реальными запросами с доказанным контрактом полноты, ошибки не маскируются под пустой список. Режим read-only подтверждён.

## 8. Этап S3-N6 — полная цепочка обнаружения и уведомления

**Требования:** FR-03, FR-04, FR-06, FR-07, FR-09; зависимости N2+N4+N5.

**Порядок работ:**
1. Владелец отдельно подтверждает первичный baseline и allowlist. Unknown user **не становится автоматически доверенным**.
2. Объединить confirmed Dahua snapshot → M1 diff → durable N2 pending → M2B retry → Telegram M2A → durable ACK и baseline commit.
3. Сохранить event ID на epoch/snapshot, предусмотреть дедупликацию и безопасное восстановление после reset во время send/commit.
4. Проверить на отдельном **тестовом** Dahua по отдельному разрешению создания/изменения/удаления пробной учётной записи; все методы ESP на этом этапе только read-only.
5. Протестировать потерю Wi-Fi, Dahua, Telegram, USB/питания, overflow, неверное время, конфликт snapshot. OFFLINE/DEGRADED/FAULT должны быть видны и не превращаться в «всё чисто».

**Приёмка:** новая тестовая учётная запись фиксируется в валидном полном snapshot, событие появляется в Telegram, ACK не теряется при отказе и состояние правдиво отображается.

## 9. Этап S3-N7 — безопасность, обновления и release gating

**Требования:** FR-07, FR-08, FR-09, FR-10, SEC-01..07.

**Порядок работ:**
1. Зафиксировать S3 partition map на 16 MiB Flash, размер bootloader/OTA slots, memory high-water mark, PSRAM/SRAM и энергопотребление по действительной сборке.
2. На **отдельной необратимо тестируемой плате** и лишь после согласования eFuse операций провести проверку Secure Boot v2, Flash Encryption, NVS Encryption; не считать их активными по одной компиляции.
3. Реализовать signed OTA, anti-rollback и политику rollback, проверить отказ обновления/питания, старую подпись и ключи. Сохранение и отзыв ключей — отдельный security process.
4. Независимый code/security review: TLS, локальный MITM, доступ к USB, storage tampering, журналирование, Wi-Fi races, auth/Dahua endpoints, Telegram rate limits, WDT/heap.
5. Повторить regression/negative/HIL тесты, проверить восстановление factory на отдельной плате; не прошивать рабочую C3.
6. Заполнить release evidence matrix и явно принять остаточные риски. Если P0/P1 блокеры остаются — клиентский релиз запрещён.

**Приёмка:** подтверждённые независимые артефакты build/host/HIL/security/rollback, воспроизводимость тестов, процедура восстановления, а не заявление «100% защищено».

## 10. Единые критерии готовности каждого этапа

Для каждого шага до начала реализации:
1. Актуальная ветка и чистота git worktree подтверждены; существующие несвязанные изменения не затронуты.
2. ТЗ/контракт, угрозы, инварианты, отрицательные тесты и независимый oracle записаны **до** кода.
3. Исследованы реальные исходники и используемый ESP-IDF API, версии и hardware capabilities.
4. Изменены только согласованные модули; secrets test fixtures синтетические.
5. Host unit + negative + ASan/UBSan + static analyzer и нужные регрессии — выполнены и зафиксированы с exit status.
6. ESP-IDF reconfigure/build/size, diff check и source security review — выполнены при соответствующих изменениях; **build PASS не равен HIL PASS**.
7. HIL и действия с платой — только после отдельного разрешения, записанных критериев и проверенной процедуры rollback.
8. В TASKS.md, STATUS.md, DECISIONS.md записаны: изменения, результаты PASS/FAIL/NOT RUN/BLOCKED, остаточные риски и следующий gate.

### Матрица блокирующих сценариев

| Fault | Обязательное поведение | Где проверять |
| --- | --- | --- |
| Pairing replay / чужой ключ | Reject, no secrets committed | N1 host + HIL |
| NVS не инициализирована / нет защищённого ключа | UNPROVISIONED/FAULT, no fallback plaintext | N1/N2 |
| Power cut посередине commit | Recovery без ложного delivered/clean | N2 offline + HIL |
| Telegram accepted, локальный ACK потерян | Возможен duplicate; pending не исчезает молча | N2/N4 |
| Wi-Fi IP hint от старой попытки | No ONLINE/transport grant | N3 host + HIL |
| TLS/CA/hostname failure | Запрет отправки, no ACK, DEGRADED | N3/N4 |
| AP unavailable, Internet unavailable | Bounded retries, resources retired | N3/N4 |
| Dahua unknown/partial JSON | Validated_complete=0, no baseline overwrite | N5/N6 |
| Queue overflow / 8 failed attempts | Retained pending + explicit EXHAUSTED/DEGRADED | N2/N6 |
| Старое/подписанное неверным ключом OTA | Reject + known-good rollback | N7 |

## 11. Статус на момент утверждения этого плана

| Возможность | Подтверждено / не подтверждено |
| --- | --- |
| Mac → тестовый бот → телефон | Получение подтверждено скриншотом владельца |
| ESP32-S3 Telegram HTTPS | Host/mock/build PASS; real HIL NOT RUN |
| M1 и M2B-1 RAM events | Host тесты PASS; reboot persistence NOT IMPLEMENTED |
| ESP32-S3 secure provisioning | Design only, BLOCKED |
| FR-01 Wi-Fi recovery без reboot | PARTIAL / BLOCKED |
| ESP32-S3 Dahua full snapshot | NOT VERIFIED |
| Реальный end-to-end мониторинг и secure OTA | NOT RUN / NOT IMPLEMENTED |

Ни одно из требований этого документа не считается реализованным лишь потому, что оно включено в план.

## 12. Источники и внутренняя трассировка

- Espressif ESP32-S3 Flash Encryption, ESP-IDF v5.5.6: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/security/flash-encryption.html
- Espressif NVS, versioned programming guide: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/storage/nvs_flash.html (контракт storage; параметры S3 перепроверить отдельно до внедрения)
- Espressif ESP32-S3 Wi-Fi: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-guides/wifi.html
- ESP-IDF HTTP Client: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html
- Telegram Bot API: https://core.telegram.org/bots/api
- Внутренние технические отчёты: [S3_ACCOUNT_MONITOR_STAGE1_VERIFICATION.md](S3_ACCOUNT_MONITOR_STAGE1_VERIFICATION.md), [S3_M2A_TELEGRAM_VERIFICATION.md](S3_M2A_TELEGRAM_VERIFICATION.md), [S3_M2B1_RAM_OUTBOX_VERIFICATION.md](S3_M2B1_RAM_OUTBOX_VERIFICATION.md), [T201E_STA_SAFE_RECONNECT.md](T201E_STA_SAFE_RECONNECT.md), [FR01_P6_HIL_VERIFICATION.md](FR01_P6_HIL_VERIFICATION.md).

**Примечание о статусе внешней документации:** некоторые versioned URLs не удалось прочитать через онлайн-инструмент в рамках этой задачи. Для стадии кодирования проверять соответствующие исходники локального ESP-IDF v5.5.6 и доступность официальной версии страниц; ссылки не являются доказательством конкретного поведения SDK без проверки.


---

## B2. Детальный пошаговый чек-лист N1–N4

# Dahua Guard ESP32-S3 — пошаговый технический чек-лист этапов 1–4

**Дата:** 2026-11-03. **Статус:** документация / ТЗ для будущих изменений; действия не выполнены этим документом.
**Главный план:** [S3_SEVEN_STAGE_EXECUTION_PLAN.md](S3_SEVEN_STAGE_EXECUTION_PLAN.md).
**Цель:** получить первое проверенное Telegram-сообщение с тестовой ESP32-S3 без хранения секрета в исходниках и без небезопасного открытия транспорта.
**Порядок:** N1 (provisioning) → N2 (durability) → N3 (Wi-Fi owner) → N4 (S3 Telegram); отдельный smoke N4 возможен только после прошедших security/network gates N1+N3. Для production alert flow N2 обязателен.

## 0. Обязательные действия до любого кодирования

- [ ] Проверить текущую ветку, HEAD и git status; несвязанные рабочие изменения сохранить.
- [ ] Прочитать AGENTS.md, PRD.md, ARCHITECTURE.md, SECURITY_PRODUCTION_PLAN.md, STATUS.md, TASKS.md, DECISIONS.md и затрагиваемые модули.
- [ ] Проверить локально версию ESP-IDF, реальную конфигурацию target, таблицу разделов и зависимости в firmware/esp32s3.
- [ ] Записать ТЗ и независимый oracle в Git отдельным коммитом **до** исходного кода.
- [ ] Согласовать threat model, safe defaults, состояние ERROR/DEGRADED и запрет destructive actions.
- [ ] Для физического теста отдельно согласовать конкретную S3, вид доступа, backup/rollback и точный перечень действий. Никакого автоматического открытия UART: оно способно вызвать reset.
- [ ] Не использовать реальные Wi-Fi/Dahua/Telegram credentials в фикстурах, Git, документации, команде shell или логе.
- [ ] Не менять C3, работающий Dahua, Flash/eFuse/NVS действующей платы без отдельного разрешения.

Все чекбоксы ниже — **планируемые**, не отмечать выполненными без тестовых артефактов.

## N1. Защищённая настройка S3: ТЗ и задачи

**Связанные требования:** FR-08; SEC-01/05/07; docs/T301_SECURE_PROVISIONING_GATE.md.

### N1-A — архитектура доверия

- [ ] Составить таблицу активов: Wi-Fi SSID/PSK, Dahua host/user/password, Telegram Bot token/chat_id, CA bundle/custom CA, ключи устройства/производства.
- [ ] Для каждого актива определить источник, срок жизни, место в RAM/Flash, кому доступен, правила логирования, ротацию и удаление.
- [ ] Определить trust boundary Mac ↔ ESP32-S3; физический USB не является аутентификацией. Выбрать поддерживаемый механизм pairing с доказуемой проверкой владельца.
- [ ] Утвердить уникальную device identity, provisioning-epoch, nonce, replay store, TTL и защиту pairing от MITM; без самодельного криптографического протокола.
- [ ] Уточнить GPIO/кнопку maintenance на реальной схеме платы; пока GPIO неизвестен — не активировать этот режим на устройстве.
- [ ] Разделить роли installer/owner, отказ чужому устройству и recovery при утрате identity.
- [ ] Зафиксировать threat model в отдельном ADR и подписать интерфейс разрешения: только авторизованный owner может COMMIT/ROTATE/REVOKE.

### N1-B — схема конфигурации, validation и состояния

- [ ] Утвердить DeviceConfig v1: version, configuration generation, Wi-Fi 2.4 GHz, Dahua endpoint/identity, Telegram numeric chat_id, secret handles и CA policy.
- [ ] Задать пределы размера, допустимые символы, типы, хранение пустого поля и ошибки нормализации. В test fixtures не класть реальные секреты.
- [ ] Состояния: UNPROVISIONED, MAINTENANCE, PAIRING, VALIDATED, COMMITTING, ACTIVE, DEGRADED, REVOKED, FAULT.
- [ ] Переходы WRITE/COMMIT только после проверенного owner pairing; повтор, rollback generation, mismatched device ID/TTL => отказ.
- [ ] Создать чистый C11 parser/validator/state machine без вызовов Wi-Fi/Flash/USB.
- [ ] Любой сбой validate/store/crypto -> NO_NETWORK или DEGRADED; не стартовать Telegram/Dahua из ошибок конфигурации.

### N1-C — выбор защищённого хранилища

- [ ] Проверить точные API и зависимости NVS Encryption на ESP32-S3/ESP-IDF v5.5.6 по установленному SDK и официальной документации.
- [ ] Выбрать key management (сгенерированные per-device ключи, защищённый источник ключа), partition map и однозначный provisioning factory flow.
- [ ] Не путать Flash Encryption и NVS Encryption, не считать флаг раздела достаточной защитой без аппаратной настройки.
- [ ] Сначала реализовать store mock и atomic schema migration model с ошибками open/write/commit/close/read.
- [ ] Для реального hardware-backed store требуется отдельная тестовая S3 и явное разрешение на eFuse/security изменения; без него backend остаётся offline/NOT RUN.
- [ ] Убедиться, что SDK/HTTP debug уровень не раскрывает Telegram URL path с token; создать negative build test на опасные конфигурации.
- [ ] При wipe очищать **свои** буферы, документировать остающиеся неконтролируемые SDK/heap копии (без заявления об их полном уничтожении).

### N1-D — проверка и выход

| Test ID | Действие | Ожидаемый результат | Доказательство |
| --- | --- | --- | --- |
| N1-01 | Незнакомая identity / неверная подпись | Reject, нет записи/передачи секретов | Unit host |
| N1-02 | Повтор nonce, устаревший TTL | Reject, state не ACTIVE | Unit host |
| N1-03 | Несовместимая версия schema / oversized blob | Reject, отсутствие OOB | ASan/UBSan |
| N1-04 | Ошибка atomic COMMIT / power cut | Старый валидный state или явный UNPROVISIONED | Mock fault injection |
| N1-05 | Неверная CA/HTTPS policy | Не отключать сертификатную проверку | Config test |
| N1-06 | Ошибка ключей/secure store | Без plaintext fallback и network startup | Host + HIL отдельно |
| N1-07 | Rotation/revoke + старое поколение | Старый токен/поколение отклоняется | Host |
| N1-08 | Проверка log/Flash backup | Отсутствие открытого текста в отдельно разрешённом дампе | HIL+security review |

**Gate N1-HOST:** validated state machine, synthetic secrets only, ASan/UBSan, negative signature/replay tests.
**Gate N1-HIL:** независимая проверка key protection/storage/authorized input на отдельной плате.
**Gate N1-PRODUCTION:** hardware security и provisioning подтверждены end-to-end, production credentials допустимы только после этого; иначе BLOCKED.

## N2. Durable outbox и восстановление после сбоя

**Связанные требования:** FR-06/09, M1, M2A, M2B-1; нужен N1 secure store.

### N2-A — контракты хранилища

- [ ] Не создавать второй independent FIFO. M1 остаётся источником pending событий, N2 сохраняет журнал его согласованных состояний.
- [ ] Выбрать event identity (не только локальный volatile ticket), baseline generation, snapshot generation и повторяемый deterministic serialization.
- [ ] Для каждого события определить состояния STAGED, IN_PROGRESS, API_ACCEPTED, DURABLE_ACKED, COMMITTED; после timeout состояние отправки может быть UNKNOWN (возможно Telegram уже получил сообщение).
- [ ] Определить общий атомарный commit для pending+candidate+baseline+ACK, оценить worst-case Flash footprint для 64 accounts/128 alerts.
- [ ] Выбрать проверяемую integrity strategy: torn write detection, version/generation и защита от rollback/tamper, не полагаться на CRC как на authentication.
- [ ] При переполнении capacity → явный DEGRADED/FAULT, не удалять критические события молча.
- [ ] Зафиксировать wear budget: максимальные записи за сутки/год при 30s polling, M1 diff и retries. Параметры после измерений, не придуманные значения.

### N2-B — реализация без устройства

- [ ] Сначала mock append/commit/read/restart backend. Инжектировать отказ **перед/после каждой** границы записи/commit.
- [ ] Проверить serialisation format, миграции schema, восстановление старого валидного commit.
- [ ] Проверить согласованность: нельзя persist «доставлено» до надёжной записи pending и подтверждения API.
- [ ] N2 blocker: existing M1 ACK mutates RAM baseline immediately; implement/review transaction commit sequencing and retain M1 regression tests before enabling persistent ACK.
- [ ] Проверить отказ Telegram, 429, Wi-Fi offline, TICKET REVOKED, EXHAUSTED, очередь 128/129, RAM exhaustion и чужой epoch.
- [ ] Проверить тест «API принял, power cut до локального ACK» — допускается дубль после восстановления, но нельзя молча потерять событие.
- [ ] Подключить real backend только после защиты N1; отдельно проверить multi-key commit в выбранном SDK, не предполагая атомарность группы ключей.

### N2-C — аппаратное подтверждение

| Test ID | Сбой | Ожидание |
| --- | --- | --- |
| N2-01 | Reset до постановки события | Исходный baseline, повторное обнаружение либо сигнал о недоказанности |
| N2-02 | Reset после durable staged | Pending восстанавливается |
| N2-03 | Reset в середине blob/commit | Recovery последнего валидного поколения или явный FAULT |
| N2-04 | Reset после Telegram response до persisted ACK | Pending может быть повторно доставлен, но не исчезает |
| N2-05 | Reset после persisted ACK до baseline commit | Replay idempotent; нет нового ложного account change |
| N2-06 | NVS full/corruption/keys unavailable | Нет сброса данных «в ноль», DEGRADED и запрещён ложный ONLINE |
| N2-07 | Queue full, long offline, 8 failed retries | Событие сохраняется, EXHAUSTED виден диагностике |
| N2-08 | Большой объём записи / profiling | Измерены Flash write rate, SRAM/stack, latency |

**Gate N2-HOST:** fault-injection oracle на каждой границе + ASan/UBSan + emulator/model integrity.
**Gate N2-HIL:** защищённый носитель, power-cycle tests и rollback, секреты вне логов.
**Gate N2-PRODUCTION:** ни один известный отказ не приводит к тихому «доставлено» при отсутствии подтверждения и persistent commit.

## N3. Wi-Fi reconnect и ownership реальных TCP/TLS

**Связанные требования:** FR-01, FR-07, SEC-03; T-201/P3–P6.

### N3-A — реальная модель ESP-IDF

- [ ] Сверить installed esp_event, esp_wifi, esp_netif/lwIP/HTTP API v5.5.6 с документацией.
- [ ] Повторить ранее выявленную гонку stale GOT_IP/CONNECTED; событие не содержит надёжный attempt ID.
- [ ] Зафиксировать invariant: callback только hint. ONLINE возможен только по действительному доказательству сети и аутентифицированной операции; IP/association сами по себе не разрешают доступ.
- [ ] Определить поколение сети (epoch), generation tickets, persistent owner task, transport admission, revoke и полное I/O retirement.
- [ ] Реализовать cancel-safe adapter с гарантированным ownership fd/TLS/client handles и явным cleanup ACK (не использовать тестовый bool как доказательство реального освобождения).
- [ ] Не удалять существующий connect_used fail-closed guard до доказательства корреляции между producer и новой попыткой.

### N3-B — сценарии отказа

| Test ID | Сценарий | Ожидаемое |
| --- | --- | --- |
| N3-01 | CONNECTED/GOT_IP без проверки | NO ONLINE, no TLS admission |
| N3-02 | Старый GOT_IP после нового connect | No stale network grant |
| N3-03 | Один и тот же IPv4 после AP restart | Не принимаем IP за epoch |
| N3-04 | AP выключен на IN_FLIGHT TLS | Cancel, revoke; новые операции запрещены до real retirement |
| N3-05 | Закрытие TCP/TLS завершилось позже timeout | Состояние STALLED/FAULT, поздний success не ACK |
| N3-06 | Wrong Wi-Fi PSK / no DHCP | Bounded retry/DEGRADED, no reboot-only workaround |
| N3-07 | DNS/Internet не работают, LAN Wi-Fi есть | Telegram недоступен, но нет ложного подтверждения |
| N3-08 | Queue overflow/task stall/memory fault | Fail closed, no use-after-free |
| N3-09 | AP off/on в HIL | Восстановление без reset и с новыми sockets |
| N3-10 | Rapid AP flap под нагрузкой | Никаких stale completions, leaks, дублей ownership |

### N3-C — HIL перед интеграцией

- [ ] По отдельному разрешению подтвердить выбранную S3, действующую прошивку, backup и rollback; не вмешиваться в рабочую C3.
- [ ] Использовать тестовую AP/SSID и синтетические endpoints.
- [ ] Зафиксировать timestamps, epoch, SDK events, TCP/TLS cleanup, heap/stack and reset reason (без реальных credentials).
- [ ] Не объявлять reconnect PASS без AP loss/rejoin и подтверждённого нового HTTPS I/O.

**Gate N3-HOST:** race tests/TSan при применимости, static analyzer, ESP-IDF compile-only.
**Gate N3-HIL:** verified no-reboot AP recovery + old resource retirement + network admission proof.

## N4. Первое Telegram-сообщение непосредственно с S3

**Связанные требования:** FR-06, SEC-03; нужен минимум N1-HIL и N3-HIL. N2-HIL необходим для учётных событий, но не для **отдельного одноразового** тестового сообщения.

### N4-A — подготовка теста

- [ ] На Mac уже показано получение фиксированного сообщения от Telegram-бота. Это нельзя переносить на статус S3.
- [ ] Выбрать отдельный тестовый бот, тестовый chat ID, отдельный AP 2.4 GHz и отдельную ESP32-S3.
- [ ] Подтвердить owner pairing и передачу секретов N1 без plaintext USB/SoftAP; если нельзя — не запускать hardware Telegram.
- [ ] Встроенные CA bundle, hostname verification, time validity и запрет SDK DEBUG-выпуска URL path с токеном подтверждены.
- [ ] Запросить отдельное разрешение на прошивку указанной платы/раздела и проверить восстановление заводского образа.
- [ ] Разделить smoke target (один фиксированный текст, не Dahua и не M1) от постоянного мониторинга.

### N4-B — реализация и тесты

- [ ] Использовать ранее проверенный s3_telegram_delivery + s3_telegram_https, не писать второй HTTP-клиент.
- [ ] Пустить отправку только из действительного network owner после доказательства readiness времени, DNS, TLS; не вызывать из event callback.
- [ ] Ввести один test run ticket/epoch и completed-cleanup ACK. При revoke/timeout старое completion не может подтвердить новое поколение.
- [ ] Требовать HTTP 200, JSON ok=true, положительный message_id и matching chat.id. Наличие 200 само по себе недостаточно.
- [ ] Ровно один явный send; без автоматических повторов/спама при неудачном smoke.
- [ ] Синтетические host tests: TLS trust failure, 401/403/429, wrong chat, response overrun, malformed JSON, expired clock, DNS fail, late ACK.
- [ ] Собрать отдельную прошивку; измерить internal SRAM/PSRAM, TLS peak, stack, watchdog, retry side effects.
- [ ] На отдельной S3 доказать, что сообщение физически пришло на телефон, и сравнить timestamp/request epoch/ответ API. Не публиковать token и полный URL в отчёте.

### N4-C — таблица результатов для отдельного HIL отчёта

| Evidence | Ожидаемый факт | До теста |
| --- | --- | --- |
| Device identity / app hash / SDK | Версия устройства и прошивки известна | NOT RUN |
| Secure provisioning | Авторизованное получение тестового токена | NOT RUN |
| Wi-Fi + real TCP/TLS | Успешное подключение с CA/hostname validation | NOT RUN |
| Telegram Bot API | 200 + ok=true + matching chat.id/message_id | NOT RUN |
| Телефон | На отдельном тестовом чате пришло фиксированное сообщение от S3 | NOT RUN |
| Отказы | Wrong token/CA/DNS/Internet → отказ без false ACK | NOT RUN |
| Lifecycle | После AP off/on прежний TLS освобождён, новый работает | NOT RUN |
| Безопасность | Нет токена в UART/logs/dumps/Git | NOT RUN |
| Rollback | Прежнее приложение и partition table восстановлены | NOT RUN |

**Gate N4-HOST:** независимые тесты Telegram JSON, CA/hostname error, отмены, stale ticket, bounded memory и sdkconfig logging guard; ESP-IDF сборка без токена.
**Gate N4-HIL:** все подтверждённые результаты и недоказанные требования разделены. Следующий этап N5 допускается только при документированных рисках и известных отказах.

## Общий шаблон отчёта по каждой задаче

Добавить в STATUS.md / TASKS.md и связанный docs/<ID>_VERIFICATION.md:

    Task ID:
    Git branch / base SHA / final SHA:
    Requirement / acceptance oracle commit:
    Изменённые файлы:
    SDK tag / target / dependency versions:
    Host unit / ASan / UBSan / analyzer: PASS / FAIL / NOT RUN
    ESP-IDF build / size / ELF: PASS / FAIL / NOT RUN
    HIL device / board / test window: PASS / FAIL / NOT RUN
    Реальный Wi-Fi/TLS/Dahua/Telegram: PASS / FAIL / NOT RUN
    Secret/Flash/eFuse safety: PASS / FAIL / NOT RUN
    Known P0/P1 blockers:
    Permission / recovery evidence:
    Risk owner / accepted residual risks:
    Next stage:

**Важно:** ТЗ и тесты — не независимое доказательство того, что конкретная S3 уже мониторит Dahua. Аппаратные подтверждения и документированный отзыв токенов/ключей обязательны перед клиентской установкой.

---

## B3. Детальный пошаговый чек-лист N5–N7

# Dahua Guard S3 — детальный пошаговый чек-лист этапов N5–N7

Дата: 2026-11-03. **Статус: запланировано, НЕ реализовано и не испытано в рамках этой документационной задачи.**

Основной единый документ: [S3_UNIFIED_MASTER_PROMPT.md](S3_UNIFIED_MASTER_PROMPT.md). Этот файл дополняет [N1–N4](S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md) и включён в основной мастер-промпт полностью.

Правила из AGENTS.md и PRD.md обязательны: сначала oracle/negative tests, затем код и host/build, потом разрешённый HIL. Работающая C3 не меняется. Внешние системы, Flash, eFuse, реальные Dahua accounts — отдельное согласование; автоматическое удаление аккаунтов исключено.

## N5. Read-only Dahua и доказуемая полнота списка пользователей

**Требования:** FR-02, FR-03, FR-05; SEC-04/06. **Зависимости:** N1 и N3, минимально привилегированная тестовая учётная запись и изолированный стенд. До согласования реального сетевого исследования разрешены только локальная документация, модели и синтетические фикстуры.

### N5-A — идентификация и контракт оборудования

- [ ] Сверить модель и firmware/build именно каждого испытываемого Dahua по документируемому безопасному способу. В проекте описаны две *разные* модели: тестовая DHI-XVR5104C-S2 и целевая DHI-NVR2216-I. Совместимость переносить нельзя.
- [ ] Описать плату/сеть стенда, диапазон адресов (без конкретных приватных IP в Git), роль тестовой учётной записи и согласованное окно запросов.
- [ ] Исследовать официальную документацию производителя для конкретного firmware и фактические read-only ответы; **не предполагать**, что метод RPC2 `userManager.getUserInfoAll` поддерживается, пока реальный ответ это не подтверждает.
- [ ] Перепроверить, существует ли у конкретного Dahua корректно проверяемый HTTPS. Для HTTP — отдельная запись риска перехвата/подмены трафика, изоляция LAN/VLAN/ACL; не называть изоляцию сквозным шифрованием.
- [ ] Согласовать частоту запросов, backoff/timeout и защита от перегрузки рабочего регистратора; не проводить массовый опрос, mutation calls или тесты учётных записей без отдельного разрешения.
- [ ] Для двухэтапной авторизации определить session lifetime, challenge handling, logout, отклонённые и повторные challenge. Подтвердить, как безопасно отличать истёкшую сессию от пустого списка.
- [ ] Зафиксировать версионированную таблицу конкретных поддержанных RPC2/CGI методов и полей; все неизвестные считать UNVERIFIED.

### N5-B — построение снимка и критерий `validated_complete`

- [ ] Изучить `firmware/esp32s3/main/dahua_snapshot.{c,h}`, `dahua_rpc2_client.{c,h}`, `dahua_rpc2_https.{c,h}` и host tests, не переписывать рабочий парсер без основания.
- [ ] Установить проверяемое доказательство полноты: число элементов, правило пагинации/обхода, завершающий маркер, total/limit/offset (только если подтверждены действительной схемой), соответствие идентификатора запроса и стабильность чтения. Если нельзя доказать полноту — **`validated_complete=0`**.
- [ ] Различать форматно корректный JSON (`SNAP_FORMAT_VALID_UNVERIFIED`) и действительно полный снимок. Не добавлять вручную `validated_complete=1` для обхода блокера.
- [ ] Рассмотреть конкурентные изменения пользователей во время страниц/повторного запроса. Выбрать стабильный способ чтения или явно помечать снимок INVALID/UNVERIFIED при неоднозначности.
- [ ] Определить лимиты: текущие `DAHUA_MAX_RPC_BYTES=16384`, `DAHUA_MAX_USERS=64`, `DAHUA_MAX_NAME=32`; проверить, достаточны ли они именно для реального ответчика. Превышение лимита => отказ, не обрезка с выдачей полного списка.
- [ ] Проверять duplicate/case-conflicting имена, отсутствие полей, неверные группы, некорректную кодировку, NUL, JSON nesting, размер и неизвестные обязательные поля.
- [ ] Ввести типизированные результаты и причины DEGRADED: AUTH_FAILED, TRANSPORT, PARTIAL, OVERFLOW, VERSION_UNSUPPORTED, DEVICE_CHANGED. Такие коды — проектный контракт, а не заявление о существовании готовых enum.
- [ ] Секреты, session ID и необезличенные ответы не писать в stdout, Git или отчёт. Тестовые фикстуры — строго синтетические либо локально обезличенные с отдельной проверкой.

### N5-C — независимая матрица тестирования

| Тест | Инъекция или вход | Ожидаемый результат |
| --- | --- | --- |
| N5-01 | Полный подтверждённый ответ выбранной firmware | Snapshot подтверждён только проверенным доказательством полноты |
| N5-02 | HTTP 200, но неполный список/страница | `validated_complete=0`, baseline не меняется |
| N5-03 | HTTP 401/403, неверный пароль, expired session | AUTH/DEGRADED, не пустой список |
| N5-04 | Недоступный Dahua, timeout, закрытая TCP-сессия | TRANSPORT/DEGRADED, bounded retry |
| N5-05 | 0 пользователей | Безопасно трактовать по контракту; не объявлять «без аккаунтов», если факт полноты неизвестен |
| N5-06 | Дубли имён/групп, изменение регистра | Reject либо проверенное явно определённое поведение |
| N5-07 | 65 пользователей, >16384 bytes, truncated body | Отказ и сигнал OVERFLOW, не silent truncation |
| N5-08 | Wrong RPC ID, неправильная схема, extra trailing data | Reject/UNVERIFIED |
| N5-09 | Смена пользователей между страницами | Reject/UNVERIFIED, не ложный ADDED/REMOVED |
| N5-10 | Старая завершившаяся сессия после network epoch switch | Поздний ответ не обновляет snapshot |
| N5-11 | Устройство другой модели/firmware | Отдельная матрица совместимости, нет переноса PASS |
| N5-12 | Отсутствие записи в Dahua log | Не выводить отсутствие атаки/изменений только по отсутствию записи |
| N5-13 | Read-only учётная запись не имеет нужных прав | Явная ошибка/DEGRADED, не попытка получить администратора автоматически |

### N5-D — реализация и hardware gates

- [ ] До кода записать oracle и fixture provenance. Host: C11 negative/boundary tests, memory sanitizer, fuzz malformed JSON, static analyzer, regression M1/M2A/M2B/FR-01.
- [ ] Реализовать **только чтение** с endpoint/host validation и ограничением количества одновременных RPC. Никаких userManager add/remove/edit/reset.
- [ ] Проверить read-only и logout на выделенном Dahua после отдельного согласования, с коротким набором запросов и контролем нагрузки.
- [ ] Зафиксировать реальные наблюдения *раздельно по модели и firmware*, редактируя секреты/идентификаторы до сохранения.
- [ ] Проанализировать риск MITM при HTTP и выбор сегментации; не заявлять гарантии подлинности без защищённого канала.
- [ ] Gate N5-HOST: формат, полнота, ошибки, дедупликация и bounds доказаны независимыми тестами.
- [ ] Gate N5-HIL: подтверждены реальные методы/версия, полнота, auth, корректная деградация, read-only; другая модель требует повторных испытаний.
- [ ] Gate N5-RELEASE: незавершённые P0/P1 по полноте или transport authenticity блокируют запуск мониторинга.

**Артефакты:** обновлённая `docs/DAHUA_COMPATIBILITY_MATRIX.md`, API contract/verifier, redacted fixture provenance, host tests, read-only HIL evidence, threat review.

## N6. Полная система мониторинга и уведомлений

**Требования:** FR-03/04/06/07/09; зависимость N2 durable, N4 Telegram на реальной S3, N5 verified complete snapshots. Невыполненные gates запрещают full runtime, но не мешают offline интеграционной модели.

### N6-A — жизненный цикл мониторинга

- [ ] Разделить явно доверенный `owner-approved baseline`, allowlist и фактически наблюдаемый список: первый снимок не является автоматическим разрешением новым аккаунтам.
- [ ] Задать states UNCONFIGURED, INITIALIZING, VERIFYING, ONLINE, DEGRADED, AUTH_ERROR, QUEUE_STALLED, FAULT. ONLINE запрещён, если нет полного Dahua snapshot, актуального network owner или требуется восстановление persistent outbox.
- [ ] Сериализовать источники через single owner task и generation IDs. Изолировать изменение списка аккаунтов от отправки в Telegram и записи durable journal.
- [ ] Определить идентификатор события (устройство/epoch/snapshot generation/account/action), сериализацию и идемпотентную дедупликацию; токен RAM M1 сам по себе не долговечен.
- [ ] Спроектировать end-to-end ledger: validated snapshot → diff M1 → **durably persisted pending** → ticket outbox → verified Telegram HTTPS ACK → **durable ACK** → commit baseline. Не обходить критическое противоречие M1: финальный ACK уже меняет RAM baseline. Требуется separate protocol перед общей активацией.
- [ ] Определить, как продолжать контролировать новые snapshots при pending queue M1 (`observe` возвращает BUSY). Без отдельной стратегии возможно пропустить кратковременные изменения: не объявлять «100% detection».
- [ ] Определить, как уведомлять о DEGRADED, потере Dahua/Telegram и переполнении, когда Telegram сам недоступен: локальный статус/индикатор и durable error record, без бесконечного повтора.
- [ ] Во время INITIALIZING запретить автоматическое обновление baseline без авторизованного подтверждения владельца и доказательства полноты.

### N6-B — разработка и независимые тестовые сценарии

| Тест | Сценарий | Ожидаемый результат |
| --- | --- | --- |
| N6-01 | Владелец не подтвердил baseline | NOT_READY, никакого доверенного allowlist |
| N6-02 | Первый полный снимок одобрен | Явный baseline commit, старые аккаунты не названы «новыми» |
| N6-03 | Новый `guest` в следующем полном снимке | ADDED event, persistent pending, Telegram alert |
| N6-04 | Удаление/изменение группы/регистра | REMOVED/CHANGED с корректным типом, без удаления на устройстве |
| N6-05 | Неполный/поддельный Dahua snapshot | Никакого baseline/allowlist commit |
| N6-06 | Telegram 200 + `ok=false` или wrong chat | Нет ACK, pending остаётся |
| N6-07 | Telegram принял, потеря ACK/питания до commit | Повтор возможен; не терять pending молча |
| N6-08 | 8 failed attempts и переполнение | QUEUE_STALLED/DEGRADED/FAULT; без ложной чистоты |
| N6-09 | Разрыв Wi-Fi во время TLS и поздний callback | Старый ответ не ACK новый epoch |
| N6-10 | Reboot до/после каждой durable commit boundary | Корректный recovery или явный fail-closed |
| N6-11 | Новые изменения пользователей, пока M1 BUSY | Видимая ограниченная доступность, не ложное отсутствие изменений |
| N6-12 | Dahua auth revoked/expired, RPC unavailable | AUTH_ERROR/DEGRADED, не пустой список |
| N6-13 | Дубликат одного события после retries/reboot | Строгая event identity; no silent loss, документирован возможный дубль |
| N6-14 | Invalid Telegram token/chat, нет времени/CA | Очередь не ACK, статус DEGRADED |
| N6-15 | Нет записей в Dahua log | Не заключать, что вторжений нет |

### N6-C — HIL и согласование операций Dahua

- [ ] Сначала host интеграционный сценарий с **синтетическими** аккаунтами, ответами API и mock TCP/TLS; независимые expected outcomes до реализации.
- [ ] Разработать telemetry c redacted event IDs, count/queue state, reset reason, heap/stack high-water и latency без имён клиентов, IP/паролей/токенов.
- [ ] Для изменения тестового аккаунта использовать **только разрешённый тестовый регистратор**, предварительно утверждённый план создания/восстановления. ESP32-S3 не отправляет изменяющих RPC.
- [ ] В тесте «добавление аккаунта → Telegram» фиксировать время команды на стенде, последующий доказанно полный snapshot, M1 event ID, persist state, Bot API verified ACK и сообщение на телефоне.
- [ ] Провести длинные негативные сценарии: AP off/on, Internet only outage, Dahua reboot, неправильная авторизация, Telegram revoke, power cut, NVS fault, OOM. Определить измеряемые пороги отказов перед запуском.
- [ ] Отдельно оценить надёжность обнаружения: polling не замечает изменения между снимками, если API/журнал не содержит такого следа. Ограничение отражать в отчёте и описании продукта.
- [ ] Gate N6-HOST: все contract/negative сценарии без ложного ACK и рассинхронизации очереди.
- [ ] Gate N6-HIL: после разрешённых испытаний на тестовом Dahua и S3 подтверждена полная цепочка, сохранность или явная ошибка при power cut.
- [ ] Gate N6-RELEASE: пока любой транспорт/хранилище/complete snapshot неоднозначен, продукт НЕ объявляется действующим мониторингом.

**Артефакты:** E2E state diagram, trace matrix, redacted integration logs, durability tests, production DEGRADED behavior, owner approval evidence (без credentials).

## N7. Защита клиентской версии, OTA и release readiness

**Требования:** FR-07/08/09/10, SEC-01..07; N1–N6. Без успешных N1–N6 не делать клиентский выпуск. Операции eFuse/secure boot/Flash Encryption/антиоткат — отдельные irreversible permission gates.

### N7-A — security архитектура и ресурсы

- [ ] Повторить threat model с реальными данными N1–N6: атакующий в LAN/USB/физический доступ, подмена Dahua HTTP, утечки токенов, компрометация admin, подмена прошивки/OTA, replay, power cut, side channels.
- [ ] Зафиксировать board revision/chip, 16 MiB Flash, 8 MiB PSRAM, bootloader, текущую partition table и защиту eFuse по read-only проверке на конкретной плате и **после разрешения на потенциально reset-индуцирующий доступ**.
- [ ] Запроектировать два независимых OTA slots, запас размеров и recovery/factory partition; проверить совместимость partition layout с реальной заводской разметкой перед записью.
- [ ] Зафиксировать подпись и проверку образа, key generation/custody/rotation/revocation, security version и политику rollback. Не переносить C3 boot settings на S3.
- [ ] Проверить Secure Boot v2, Flash Encryption, NVS Encryption и применение anti-rollback только по **официальной документации конкретного ESP-IDF/ESP32-S3**. Не считать «включены» без действительной настройки и HIL.
- [ ] Измерить реальное internal SRAM отдельно от PSRAM, largest free block, heap peaks/leaks, free stack, TLS buffers, время commit и износ Flash, загрузку CPU и питание. Пороговые значения зафиксировать до теста на основании требований и ресурсов.
- [ ] Минимизировать привилегии Dahua и поверхности атак: никаких входящих портов/необоснованного SoftAP, проверенный CA/hostname, no plaintext token logs/CLI, no default admin credentials.

### N7-B — защищённые обновления и восстановление

- [ ] Проверить версионированные подписанные OTA образы и условия отклонения неправильной подписи, downgrade/rollback, несовместимых разметок и неверного размера.
- [ ] Проверить сценарий OTA с неполной загрузкой, обрывом Internet, reset во время записи, corrupted app, failed self-test и возвратом к known-good firmware.
- [ ] Обеспечить сохранение секретов и durable alerts при OTA/rollback, schema migrations, смене boot slot; нарушение => fail closed, явно диагностируемое состояние.
- [ ] Репетировать backup+restore на отдельной тестовой плате без реальных клиентских секретов. После включения необратимых fuse пути rollback могут измениться — не обещать возможность записать неподписанную прежнюю factory image.
- [ ] Перед eFuse: обязательное письменное описание конкретного действия, точки невозврата, выбранной платы, ограничения debug/recovery, backup SHA-256, подтверждение владельца и отдельное согласование. В документации нет права на прожиг.
- [ ] Зафиксировать процедуру отзыва скомпрометированного бота/ключа, ручного восстановления и безопасного factory reset с проверкой полномочий.

### N7-C — независимая матрица безопасности

| Тест | Сценарий | Критерий |
| --- | --- | --- |
| N7-01 | Подмена/отсутствие TLS сертификата Telegram | Отказ соединения, нет ACK |
| N7-02 | Перехват/изменение Dahua HTTP в LAN | Риск продемонстрирован/оценён, компенсирующие меры задокументированы; не заявлять authenticated HTTP |
| N7-03 | Подмена ESP32 firmware или неподписанная OTA | Устройство отклоняет образ только после настоящего secure boot/HIL, иначе NOT VERIFIED |
| N7-04 | Downgrade и попытка anti-rollback обхода | Проверенный отказ/rollback в допустимую версию |
| N7-05 | Power cut при OTA/staged alert/storage commit | Возврат известной рабочей версии и честный статус очереди |
| N7-06 | Утечка token через DEBUG HTTP path/UART/Crash dump | Секрет не обнаружен в доступных проверенных каналах |
| N7-07 | Replay provisioning / неизвестный installer | Reject, не менять security state |
| N7-08 | Heap/stack pressure, Wi-Fi flapping, TLS reconnection | Нет memory corruption, stale ACK, watchdog reset; реальные лимиты измерены |
| N7-09 | NVS full/corrupt, ключ потерян | Нет plaintext fallback и ложного ONLINE |
| N7-10 | Неверная модель Dahua/смена firmware | Compatibility gate fail, не auto-allowlist |
| N7-11 | Потеря владельцем токена/устройства | Документированный revoke/re-provision без чужого доступа |
| N7-12 | Многократная клиентская установка с одинаковым token | Запрет общего секретного токена; проверка per-device secret policy |

### N7-D — release evidence и принятие решения

- [ ] Отдельный независимый security/code review (не только self-review модели, писавшей код).
- [ ] Повтор host unit/fuzz, ASan/UBSan при применимости, static analyzer и full ESP-IDF pinned build/size, а также HIL regression реальных сценариев.
- [ ] Записать неизменяемые версии firmware и build SHA-256, SDK/board, список испытаний, загруженную партицию, reset counts и условия теста.
- [ ] Зафиксировать физическую проверку security flags, key provisioning/rotation, OTA verification, anti-rollback, failure recovery. Не выдавать compile PASS за device PASS.
- [ ] Составить release blocker ledger: P0/P1 дефекты, противоречия Dahua API, незавершённый FR-01 и durable outbox — выпуск заблокирован до разрешения каждого.
- [ ] Подготовить клиентские инструкции: раздельные токены/секреты, запрет открытых входящих портов, локальная сегментация, обновление регистратора, процедуры восстановления и отчёт об ограничении обнаружения атак.
- [ ] Оформить акт GO/NO-GO по критериям FR-01..FR-10 и SEC-01..SEC-07. При неизвестных P0/P1 — **NO-GO**.
- [ ] Gate N7-HOST: воспроизводимый build + интеграционные/негативные доказательства с трассировкой требований.
- [ ] Gate N7-HIL: отдельная испытательная S3 с проверенными security mechanisms, OTA/rollback и fault scenarios.
- [ ] Gate N7-RELEASE: GO только после независимой проверки и явного принятия подтверждённых остаточных рисков; не заявлять 100% безопасность.

**Артефакты:** signed firmware manifest/attestation (без секретов), HIL & security review report, OTA/rollback verification, provisioning SOP, recovery runbook, release decision и матрица требований.

## Единый формат отчёта и правила переходов N5–N7

Для каждого подшага фиксировать: требование → оракул/негативный тест → затронутые файлы → git commit → точные команды/SDK → фактически выполненные PASS/FAIL → причины NOT RUN/BLOCKED → RAM/Flash/TLS security impact → recovery и следующий safe gate. Не отмечать DONE без доказательств.

Текущий документ — **план**, поэтому ни один N5/N6/N7 test case здесь не обозначен PASS. Все реальные RPC, запись Flash, reboot, eFuse и манипуляции учётными записями по-прежнему требуют отдельного разрешения.
