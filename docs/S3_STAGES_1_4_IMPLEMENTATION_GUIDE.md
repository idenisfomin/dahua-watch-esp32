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
