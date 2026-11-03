# S3-N1B2 / S3-N2B2 — независимый тестовый oracle и HIL release-gates

- **Дата:** 2026-11-03
- **Статус:** TEST PLAN / NOT RUN
- **Связь:** [основное ТЗ](S3_N1B2_N2B2_TECHNICAL_SPEC.md).
**Порядок:** критерии зафиксированы ДО реализации новых N1B2/N2B2 компонентов.

> Все приведённые PASS/REJECT/BLOCKED ниже — **ожидаемые исходы**, а не результаты выполненных тестов. Текущие PASS из N2B1 принадлежат историческому отчёту по N2B1. Этот план не выдаёт разрешение на работу с физической ESP32.

## 1. Независимые инварианты

- **I-01.** Отсутствие хотя бы одного доверенного доказательства не открывает store / сеть / API Dahua / отправку Telegram.
- **I-02.** Отсутствие Secure Boot/NVS Encryption/Flash Encryption (текущий sdkconfig) не может давать production-ready.
- **I-03.** Ключ не извлекается в Git/лог/дамп; Key ID и защищённый provider подтверждены, секреты раздельны по назначению.
- **I-04.** Проверка AEAD tag и binding **до** N2B1 decode в scratch; ошибки обнуляют scratch и запрещают публикацию.
- **I-05.** Generation/epoch/slot/device/owner/schema/length входят в проверяемые аутентифицируемые поля.
- **I-06.** Успешная подпись/tag не равна свежести. Без защищённого floor — нет статуса anti-rollback pass.
- **I-07.** RAM baseline, pending cursor и ACK изменяются **только после** authenticated record+commit marker+floor policy, не после `nvs_set_blob()`, bool mock, сетевого ACK или неполного readback.
- **I-08.** Не существует plaintext fallback и «обнуления очереди» после UNKNOWN/AMBIGUOUS/corrupt состояния.
- **I-09.** Повторная доставка при неясном Telegram ACK возможна; нельзя объявлять exactly-once.
**I-10.** Любой тест, который полагается только на mock, получает максимум HOST PASS, никогда HIL/PRODUCTION PASS.

## 2. Host oracle: N1B2 — ключи, identity, storage

| ID | Сценарий / вход | Независимо ожидаемое поведение |
| --- | --- | --- |
| N1-01 | Текущий sdkconfig все security флаги OFF | Preflight DENY, no hardware/key write, network remains disabled |
| N1-02 | Только `CONFIG_NVS_ENCRYPTION=y`, hardware evidence UNKNOWN | DENY; флаг конфигурации не заменяет key proof |
| N1-03 | Нет `guard_sec` или иной partition label | NOT_FOUND/BLOCKED; no fallback `nvs` |
| N1-04 | Partition отличается по subtype, размерам или layout | DENY без erase/migrate |
| N1-05 | Неподходящий HMAC key purpose/не тот eFuse slot | KEY_REJECTED; никакого generate/burn |
| N1-06 | HMAC provider registration FAIL/duplicate | DENY; cleanup без утечек и двойного free |
| N1-07 | `nvs_flash_read_security_cfg_v2()` FAIL | DENY; fail-closed и zeroized scratch |
| N1-08 | `nvs_flash_secure_init_partition()` FAIL | DENY; plaintext `nvs_flash_init()` не вызывается |
| N1-09 | Provider cleanup FAIL после частичного init | BLOCKED/diagnostic; lifecycle не объявляется OPEN |
| N1-10 | Данные чужого `device_id`, `owner_id`, owner epoch | AUTH_FAIL, никаких live updates |
| N1-11 | Некорректный/неавторизованный owner provisioning | REJECT, не сохранить секреты |
| N1-12 | Восстановление с неверным ключом/версией | AUTH_FAIL, NO forced reinitialize |
| N1-13 | Прерванная owner/key rotation на каждом I/O boundary | Старая валидная owner config либо BLOCKED, не silent takeover |
| N1-14 | Повторная инициализация после штатного close | Предсказуемое состояние, no orphaned handle |
| N1-15 | Сброс из-за heap allocation failure в mock | Bounded failure, no unintended mutation |
| N1-16 | Невалидная CSPRNG/неподтверждённая энтропия до Wi-Fi | Key/nonce generation BLOCKED, no weak fallback |
| N1-17 | Попытка записать секреты с trace/debug logging | Отсутствие значений секрета и их производных в логах/сборочных аргументах |
| N1-18 | Fake provider возвращает OK, но не выполняет authenticated readback | Production admission остаётся запрещённым |

Отдельно проверить `sdkconfig` ON/OFF варианты **compile-only** без активирования на устройстве. Список API сверяется с реальными ESP-IDF v5.5.6 headers и исходниками, а не выводится из тестового mock.

## 3. Host oracle: N2B2 — AEAD, two-slot, crash recovery

| ID | Сценарий / вход | Независимо ожидаемое поведение |
| --- | --- | --- |
| N2-01 | Standard published AEAD known-answer vector | Exact ciphertext/tag и verified decrypt; не собственный oracle из реализации |
| N2-02 | Canonical N2B1 V1 payload (до 27816 B) | Roundtrip с теми же baseline/candidate/pending/head, отдельный envelope |
| N2-03 | Неверный AEAD tag при корректной форме payload | AUTH_FAIL, scratch/live unchanged |
| N2-04 | Изменённые ciphertext/AAD: slot/epoch/gen/key ID/owner/device | AUTH_FAIL для каждого поля |
| N2-05 | Неизвестный envelope version/alg ID и truncated/oversized length | REJECT до crypto/alloc |
| N2-06 | Неверная версия N2B1 или malformed checkpoint после успешного AEAD | REJECT, no publish |
| N2-07 | Один и тот же nonce/key повторно при encrypt | REJECT или BLOCKED по заранее выбранной nonce policy |
| N2-08 | Nonce counter wrapped / collision / RNG not trusted | BLOCKED, no encryption |
| N2-09 | Generation==0, UINT64_MAX или overflow next | BLOCKED, no write |
| N2-10 | Записан PREPARED, питание пропало до readback | Текущий authenticated committed checkpoint сохраняется; pending не теряется |
| N2-11 | PREPARED write вернул fail после возможной записи | AMBIGUOUS, no blind retry/publish |
| N2-12 | PREPARED readback вернул неверный tag/bytes | BLOCKED, live unchanged |
| N2-13 | Marker write не прошёл | AMBIGUOUS/BLOCKED до recovery; без advance |
| N2-14 | Marker записан, но marker readback потерян | BLOCKED до authenticated reconciliation, не повторять ACK |
| N2-15 | Marker readback OK, trusted floor update failed | BLOCKED; restart recovery зависит от действительно trusted floor |
| N2-16 | Trusted floor advanced, marker отсутствует | BLOCKED, потенциальная несогласованность не скрывается |
| N2-17 | Два committed слота с одинаковой generation, разными tag/payload | BLOCKED |
| N2-18 | Два committed слота с невозможным gap/epoch conflict | BLOCKED |
| N2-19 | Аутентичный old Flash image при более новом независимом trusted floor | REPLAY/ROLLBACK_BLOCKED |
| N2-20 | Старый Flash image вместе с откатываемым `trusted_floor` | **Тест не считается защитой**; показать ограничение/найти независимый anchor |
| N2-21 | Fresh-empty state без внешнего подтверждения factory reset | Не считать EMPTY; BLOCKED |
| N2-22 | Чужой ключ/чужой chip с копией ciphertext | AUTH_FAIL по device binding |
| N2-23 | Потеря обоих слотов, corrupt metadata, storage exhaustion | DEGRADED/BLOCKED; не создавать пустой baseline |
| N2-24 | Publish occurs before final receipt (injected interleaving) | Invariant violation → тест FAIL |
| N2-25 | RAM live pointers и статические scratch size under limit | Нет OOB/UAF; последовательная память ограничена |
| N2-26 | Crash перед сохранением verified Telegram ACK | Pending сохраняется; возможен повтор Telegram после восстановления |
| N2-27 | Crash после durable ACK, до RAM publish | Восстанавливается authenticated committed запись, без повторного продвижения |
| N2-28 | Retry budget EXHAUSTED, затем reset | Нельзя терять ограничение/разрешать бесконечную повторную отправку |
| N2-29 | Stale M2B ticket / late TLS completion после нового epoch | Никакого ACK следующего события, old session not admitted |
| N2-30 | 10000 deterministic bad inputs + ASan/UBSan | Нет UB/stack overflow, метки ACCEPTED относятся только к verified record |
| N2-31 | Test passes with `verify=true` mock, но реальный crypto не задействован | Результат MODEL_ONLY, не security PASS |
| N2-32 | Split-brain при спорных committed/marker/floor | BLOCKED, не выбирать произвольно одну запись |

Примечание к N2-10: «восстанавливается прежний committed» только если независимо подтверждённая политика generation/floor разрешает такой rollback. Нельзя безусловно обещать эту ветвь при повреждении или несовместимом floor.

## 4. План тестирования таймлайна сбоев (предопределённые точки)

```text
T0: live baseline + trusted committed generation G
T1: N2A scratch change, G+1 prepared in RAM
T2: write alternate slot PREPARED
T3: read slot + cryptographic authentication
T4: write authenticated COMMIT marker
T5: read marker and verify generation/slot/record binding
T6: reconcile protected floor according to approved protocol
T7: durable decision -> N2A publish live / allow ACK
```

План инъекции: искусственно прерывать каждый переход T0..T7; имитировать «write physically happened but caller received error», torn/corrupt record, torn marker, buffered-vs-persistent receipt, repeated boot, double invocation и stale observer. Ожидаемый oracle: нет будущего RAM состояния без доказанного commit; событие либо сохраняется, либо явно виден BLOCKED; поддельный delivery ACK не снижает число pending.

Важно: результаты `N2-15` / `N2-16` нельзя считать PASS долговечности, пока не определено, как атомарно и независимо верифицируется сам trusted floor. Сначала ADR, затем тесты.

## 5. Проверки зависимости и отсутствующих требований

| ID | Проверка | Статус до реализации |
| --- | --- | --- |
| D-01 | Authentic key provenance & ownership (N1) | BLOCKED |
| D-02 | Device binding & AEAD key separation | BLOCKED |
| D-03 | Nonce uniqueness across power loss | BLOCKED |
| D-04 | Independent monotonic trusted floor | BLOCKED |
| D-05 | Partition size/OTA/Flash capacity/wear design | BLOCKED |
| D-06 | M2B retry/ticket durable state | BLOCKED |
| D-07 | Direct M1 ACK bypass eliminated in production | BLOCKED |
| D-08 | ESP32 hardware Secure Boot/Flash/NVS verified | NOT RUN |
| D-09 | Wi-Fi recovery without reboot (FR-01) | BLOCKED |
| D-10 | End-to-end Telegram and real Dahua snapshot | NOT RUN |

## 6. Верификация host/SDK (разрешается только при отдельном запросе на реализацию)

Ожидаемые безопасные проверки после будущей реализации:

```sh
# Из корня проекта. Пока это ПРОЕКТ команд, не отчёт о выполнении.
sh firmware/esp32s3/tests/host/run_n2b1_codec.sh
# Следующий runner назвать только ПОСЛЕ создания его реального файла.
python3 -m unittest discover -s tools -p test_s3_autopilot.py
python3 tools/s3_autopilot.py --mode offline --allow-dirty
git diff --check
# Дополнительно: Clang analyzer + ASan/UBSan + offline fuzz +
# idf.py -DIDF_TARGET=esp32s3 reconfigure build size внутри закреплённой SDK среды
```

Нельзя менять ожидания только ради зелёных тестов; каждое исправление дефекта должно иметь воспроизводимый RED→GREEN. Целью служит полный результат существующей регрессии + новые тесты, но заранее придуманное число PASS не считается доказательством. Security review отдельно от работы автора; self-review подписывать как self-review.

## 7. HIL preflight и опасные действия (НЕ выполнять без отдельного разрешения)

**Вход в HIL:** отдельная нерабочая ESP32-S3; её точные chip/revision/partition layout/прошивка, source commit, роль в сети и SHA-256 backup; рабочая C3 не используется как лабораторный стенд. Провести проверенный rollback/recovery и выделить безопасный тестовый источник питания.

**Отдельные consent gates:** прошивка новой partition table, запись во Flash/NVS, запись eFuse/HMAC key, Secure Boot v2, Flash Encryption release, удаление/изменение ключа, тесты отключения питания, последовательный порт с возможным reset. Каждый требует отдельного явного разрешения с указанием конкретной платы и операции.

| HIL ID | Стендовый сценарий | Доказательство, необходимое для PASS |
| --- | --- | --- |
| H-01 | Boot после provision существующего HMAC key | Подтверждены chip security state, active scheme, key purpose и no plaintext fallback |
| H-02 | Secure NVS write/readback, отсутствие доступных секретов в Flash dump | Только защищённый тестовый dump и подтверждённые результаты, не выводить его содержимое |
| H-03 | Изменение ciphertext/tag, восстановление | AUTH_FAIL, нет продвижения baseline |
| H-04 | Power cut на каждой T0..T7 точке в двух независимых сериях | Нет silent loss, мнимого delivery ACK и неконтролируемого erase |
| H-05 | Полная подмена Flash старой authenticated копией | REPLAY BLOCKED **только** с реально защищённым monotonic floor |
| H-06 | Обрыв питания с исчерпанием NVS/Flash страниц | Контролируемый BLOCKED/DEGRADED, отсутствует автоочистка |
| H-07 | Reboot, clear RAM, staged 128 events | Authenticated recovery всех pending или explicit BLOCKED |
| H-08 | Измерения internal heap/PSRAM/stack при TLS и двух слотах | Нет stack overflow, уложились в заранее утверждённые бюджеты |
| H-09 | Чередование commit + reset; ресурс Flash | Реальный write amplification, измерения и документированный wear budget |
| H-10 | Owner rotation/attempt tamper с прежним ключом | Unauthorized state не допускается; recovery подтверждён |
| H-11 | Security flags disabled, wrong eFuse key, altered partition | Не открывается защищённый storage/network |
| H-12 | Restore диагностической прошивки | Сохранена восстановимость и отсутствует влияние на рабочие устройства |

Критерий завершения HIL: по каждой серии сохранены (без секретов) source commit, идентификатор стенда в защищённом локальном evidence, времена, fault location, actual return code, generation до/после, disposition pending/ACK, measured memory/Flash wear, SHA-256 образов, security-state и безопасный rollback. Сборка и sanitizer PASS **не** заменяют HIL.

## 8. Финальное решение о выпуске

N1B2/N2B2 получает статус **HOST+BUILD VERIFIED** только при полном выполнении матрицы host и SDK compile-only, но это не доказательство production security. **PRODUCTION READY** только после отдельного внешнего review, HIL и подтверждённой защиты от rollback без предположений о доверенном floor. Любой P0 (ключи, nonce, защита от отката, ложный ACK, потеря pending) означает **NO RELEASE**.

## 9. Риски/открытые вопросы

1. На выбранном ESP32-S3 не доказан подходящий аппаратный монотонный журнал для частых event generations; следует исследовать внешний secure element или серверный anchor, но нельзя зависеть от постоянного интернета без отдельного требования.
2. Доступность/восстановимость после утраты eFuse HMAC key требует производственного recovery-процесса; без него утрата ключа может привести к невосстановимости данных.
3. NVS blob 27 816+ bytes и несколько копий payload могут давить на Flash/heap; максимальный объём, структура страницы и верхний размер отдельного blob проверяются перед выбором partition.
4. Периодическое шифрование большой очереди при каждом ACK может увеличить износ Flash; необходим wear-aware протокол.
5. Архитектура не защищает незашифрованный HTTP между Dahua и ESP32 от LAN MITM.

**Текущая фактическая проверка этапа N1B2/N2B2:** TESTS NOT RUN; HIL NOT RUN; implementation NOT STARTED.
