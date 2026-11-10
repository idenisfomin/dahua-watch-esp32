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
