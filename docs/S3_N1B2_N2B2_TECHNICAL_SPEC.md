# S3-N1B2 / S3-N2B2 — техническое задание на защищённое хранилище и аутентифицированный checkpoint

- **Дата:** 2026-11-03
- **Статус:** DESIGN / IMPLEMENTATION NOT STARTED
- **База:** `d679c8f` (N2B1); ветка документации `docs/s3-n1b2-n2b2-spec`.
- **Целевая платформа:** ESP32-S3-N16R8, лабораторный проект `firmware/esp32s3/`, закреплённая ESP-IDF v5.5.6.
**Требования:** PRD FR-06, FR-08, FR-09, SEC-01, SEC-05, SEC-07; AGENTS.md; SECURITY_PRODUCTION_PLAN.md.

> В этом документе «должно» означает будущее требование, а не существующую функцию. Только документация; Flash/NVS/eFuse, hardware и действующий Dahua не изменяются. Решение о ключах и rollback **не принято** до оценки реальных гарантий носителя и подтверждения внешнего источника доверия.

## 1. Подтверждённое исходное состояние

| Компонент | Что подтверждено исходниками/отчётами | Чего ещё нет |
| --- | --- | --- |
| N1B1 `s3_n1b1_secure_storage.c/.h` | Compile-only адаптер существующего HMAC eFuse key с `nvs_sec_provider_register_hmac()`, `nvs_flash_read_security_cfg_v2()`, `nvs_flash_secure_init_partition()` | Рабочий раздел `guard_sec`, ключ, readback, права владельца, HIL и доказательство стойкости |
| N2A `s3_n2_checkpoint.c/.h` | Copy-on-write и публикация RAM только после mock `persist=true` | Подтверждённо устойчивый callback, recovery после реального сбоя |
| N2B0 `s3_n2b_recovery.c/.h` | Два слота, PREPARED/COMMITTED, выбор generation через *внешний mock verifier* и *внешний trusted floor* | Криптографическая проверка и доверенный монотонный floor |
| N2B1 `s3_n2b1_codec.c/.h` | Канонический little-endian формат checkpoint V1, максимум **27 816 байт**; 23/23 offline проверок с build по отчёту | Шифрование, MAC/AEAD, защищённая Flash, scheduler retry state |
| M2B `s3_alert_outbox.c/.h` | Необязательный ACK callback в N2A; fail-closed при callback без изменения head (host-tested) | Запрет legacy direct-ACK для production, durable retry/ticket state |
| ESP32-S3 `sdkconfig` | `CONFIG_NVS_ENCRYPTION`, `CONFIG_SECURE_BOOT`, `CONFIG_SECURE_FLASH_ENC_ENABLED` выключены; single-app partition table | Настроенная аппаратная защита, проверенная схема разделов для OTA и secure storage |

Последний отчёт: `docs/S3_N2B1_OFFLINE_VERIFICATION.md`. Нынешний `main/main.c` — диагностика PSRAM, не Dahua Guard. Подтверждённые ранее 16 MiB Flash / 8 MiB PSRAM не заменяют проверку конкретного будущего производственного образца.

## 2. Назначение этапов

**N1B2 — trust/store boundary.** Разработать проверяемые интерфейсы защищённого storage backend, идентичности устройства и владельца, привязки ключей к одному устройству, ротации, обнаружения потери ключей, отказов и readback. Использовать существующий N1B1 только после отдельной проверки жизненного цикла provider и конфигурации ESP-IDF; текущие производственные флаги не включать.

**N2B2 — authenticated two-slot checkpoint.** Сохранить полностью канонический N2B1 record (baseline/candidate/pending/cursor/epoch/generation) в защищённом носителе с конфиденциальностью и криптографической целостностью, двумя слотами, проверяемым commit marker, crash recovery, защитой от неизвестного состояния и контролем rollback.

**Не является частью этих этапов:** provisioning нового eFuse на устройстве, активация Secure Boot, Flash Encryption или NVS Encryption, физическая прошивка, Wi-Fi/TLS/Dahua/Telegram runtime, OTA, управление пользователями Dahua, гарантия exactly-once доставки.

## 3. Модель угроз, активы и границы доверия

Активы: секреты Wi-Fi, Dahua и Telegram; identity владельца; baseline и подтверждённый allowlist; ожидающие события, подтверждения доставки, generation/epoch, ключи и запись о доверенной версии. Угрозы: физическое чтение/замена внешней Flash, восстановление старого снимка Flash, злонамеренная подмена/обрыв записи, повторный запуск с прежними ключами, сбой питания между write и commit, поддельный ACK, неисправный flash-driver, RAM/stack exhaustion, переполнение счётчиков, атака из LAN и злоупотребление открытыми интерфейсами обслуживания.

- `CONFIG_NVS_ENCRYPTION=y` само по себе не подтверждает наличие действующего защищённого ключа и не заменяет проверку целостности на уровне приложения. В ESP-IDF используется схема XTS-AES для NVS; её не следует выдавать за AEAD checkpoint.
- Аппаратная Flash Encryption и NVS Encryption — разные механизмы. Даже успешное шифрование Flash не является доказательством неизменности/свежести всей записи.
- eFuse HMAC key, используемый для генерации ключей шифрования NVS, **не является автоматически** отдельным ключом AEAD checkpoint. Недопустимо неявно повторно использовать XTS-ключи NVS, ключи подписи OTA или пароли Dahua.
- MAC/AEAD не даёт защиты от replay целиком старого *аутентичного* снимка. Для подтверждённого anti-rollback нужен отдельный реально монотонный источник вне откатываемого набора Flash.
- Встроенный eFuse не разрешается расходовать по поколению каждой очереди; предполагаемый «счётчик на каждый ACK» нельзя считать практичным без анализа доступных механизмов, ресурса и процедуры восстановления.
- Доверенный объект `owner_id` / `device_id` должен происходить из отдельного подлинного provisioning, а не из строки или булевого флага host-модели.
- Неизвестный источник доверия, отсутствие провайдера, потерянный MAC, противоречивые commit receipts, неподтверждённая generation, несовпадение device/owner → **BLOCKED/DEGRADED**, никогда не «нет новых событий».

## 4. Обязательная архитектура

### 4.1 Функциональные границы

```text
verified device posture + authenticated owner state   (N1B2 gate)
                        |
                key / identity provider
                        |
         crypto provider (AEAD, distinct key purpose)
                        |
 N2A copy-on-write -> N2B1 canonical encoder
                        |
        N2B2 two-slot transaction coordinator
                        |
   NVS/Flash driver abstraction (mock first, HIL later)
                        |
    authenticated readback + commit marker + floor
                        |
    only then N2A publishes updated RAM state
```

Внешние входы `owner_epoch`, `generation`, `storage_ready`, `readback_ok` и `trusted_floor` не являются доказательствами, если их создаёт сам вызывающий код без подлинного источника. Модель для host-тестов должна чётко называться `TEST_FAKE`; production adapter не может ссылаться на неё.

### 4.2 N1B2: контракты store и lifecycle

1. `preflight`: проверяет реальные аппаратные предпосылки, целевой ESP32-S3/ревизию, key purpose, Secure Boot v2 и режим Flash Encryption, включённую NVS Encryption, partition subtype/label/размер, установленный owner/device binding, а также отказ при неидентифицированной плате. По существующим выключенным флагам всегда DENY.
2. `open_existing_only`: использует **только заранее авторизованный** ключ; не генерирует, не перезаписывает и не сжигает eFuse. Ошибки провайдера/инициализации/дублированной регистрации/схемы ключа не вызывают plaintext fallback.
3. `read_authenticated`: допускает данные в RAM лишь после проверки origin, schema, length, key ID/version, binding и tag; при любой ошибке zeroize scratch и запрет публикации.
4. `write_candidate`, `readback`, `commit_marker`, `recover`, `close` — отдельные операции с исходом **OK / RETRYABLE_NOT_WRITTEN / AMBIGUOUS / AUTH_FAIL / BLOCKED**. Ошибка, случившаяся после возможной записи, не должна ошибочно классифицироваться как «точно не записано».
5. Переинициализация, orphaned provider и shutdown обязаны освобождать локальные handles по фактическому SDK контракту; lifetime используемого конфигуратора и label не должен быть нарушен. Проверить существующий N1B1 adapter на всех вариантах Kconfig, включение проекта в ELF и обработку provider cleanup.
6. Ротация ключа, смена владельца, factory reset и восстановление после потери ключа проектируются отдельными, owner-authorized транзакциями. Невозможно считать «перезаписать NVS» безопасной ротацией. Старые данные не мигрируют молча.

**Решение об источнике ключей остаётся OPEN:** необходимо отдельно подтвердить назначение HMAC eFuse block, способ получения независимого AEAD key, возможность key rotation, невозможность раскрыть ключ через UART/JTAG/core dump, а также отказ при потере hardware binding.

### 4.3 N2B2: authenticated envelope (проект, не закреплённый бинарный ABI)

Параметры внешней оболочки должны быть специфицированы в отдельном `codec_v2` ADR **до реализации**: фиксированный magic/domain separation, версия схемы оболочки и алгоритма, идентификатор отдельного ключевого домена, криптографическая привязка `device_id` и `owner_id`, epoch/generation, номер слота, payload length, уникальный nonce, ciphertext и authentication tag. Все метаданные, которые влияют на восстановление, должны быть включены в аутентифицируемые данные (AAD или ciphertext); непривязанные поле состояния/слота/поколения запрещены.

Полезная нагрузка — **байты N2B1 V1 без преобразования структуры**. Декодирование N2B1 производится только в scratch после успешной проверки AEAD; перед публикацией отдельно проверяется привязка header epoch/generation к envelope/защищённому floor.

**Криптографический выбор пока OPEN.** Предпочтение — штатный проверяемый AEAD из используемой версии Mbed TLS/ESP-IDF при наличии отдельного key source, корректного KDF/domain separation и известной политики nonce. AES-GCM допускается к реализации только после доказательства отсутствия nonce reuse при сбое питания, OTA rollback, перезагрузках, стирании слота и ротации ключа. Нельзя делать вывод «nonce уникален» из одного `esp_fill_random()`: требуются условия аппаратной энтропии (особенно при запуске до Wi-Fi), статистика и документированная политика коллизий/счётчика. Альтернативы сравнить отдельным security ADR до фиксации формата. Никаких самописных шифров, «CRC вместо MAC» или статических IV.

### 4.4 Two-slot commit / power-fail алгоритм (проектные состояния)

```text
RECOVER/VERIFY -> IDLE
IDLE -> PREPARING(alternate slot, generation+1)
PREPARING -> PREPARED_WRITTEN -> AUTHENTICATED_READBACK
AUTHENTICATED_READBACK -> COMMIT_MARKER_WRITE
COMMIT_MARKER_WRITE -> AUTHENTICATED_MARKER_READBACK
AUTHENTICATED_MARKER_READBACK -> RECONCILE_TRUSTED_FLOOR
RECONCILE_TRUSTED_FLOOR -> COMMITTED -> PUBLISH_LIVE
ANY ambiguous/error -> BLOCKED until authenticated recovery
```

Инварианты:

- Не затирать единственную валидную committed запись до подтверждения следующей; даже это не решает rollback без trusted floor.
- PREPARED не двигает checkpoint. Восстановление прежнего committed состояния разрешать **только** если внешний доказанный floor/commit protocol указывает, что это корректно.
- Два слота могут содержать предыдущую committed версию; проверить точную совместимость с N2B0 selector, включая случай generation gaps, PREPARED соседнего слота и повреждение одного слота.
- Receipt успешен лишь при криптографически аутентифицированном readback данных, подтверждённом marker и согласованной версии floor; `nvs_commit()` нельзя трактовать как доказательство атомарной multi-key транзакции без тестов.
- Публикация RAM и ACK M1 допускаются только после завершённой транзакции; при неопределённом исходе — sticky BLOCKED и восстановление, не слепой retry.
- Физическое восстановление `trusted_floor` и правила перехода marker→floor нужны как **отдельный ADR**, иначе N2B2 не может заявлять rollback protection. Если невозможно создать такой источник без сети/secure element, это документируется как ограничение или release blocker, а не скрывается.
- Протокол должен ограничивать write amplification и потребление ресурсов Flash; ресурс NVS, число blob chunks и предел `nvs_set_blob()` проверяются экспериментально на выбранной partition table. Размер одной сериализации до 27 816 B, плюс envelope, tag, два слота, маркеры и служебные записи — ёмкость не определена.

### 4.5 Scheduler и provenance ACK

Сохраняемая последовательность событий и курсор в N2B1 ещё **не включают** M2B `failures`, `retry_due`, `active_ticket`, `revoked`, `inflight`, `clock_seen` и budget. Сначала определить версионированный retry-ledger и восстановление без «прощения» исчерпанных попыток после reboot. Не продолжать старые TLS/TCP requests после рестарта; результат delivery с неясным подтверждением означает возможный дубль, а не молчаливое удаление события. Старые direct-M1 ACK пути должны быть исключены из production path после отдельного review.

## 5. Необходимые интерфейсы (семантика, НЕ несуществующие SDK API)

Контракты ниже — предлагаемые *проектные интерфейсы*, имена и сигнатуры подлежат ревью, а не вызовы ESP-IDF:

| Порт | Гарантия вызывающего | Требования к результату |
| --- | --- | --- |
| `security_posture_probe` | Без побочных эффектов, только подтверждённые runtime/Kconfig сведения | Причины DENY и UNKNOWN раздельно; не открывает network |
| `device_key_provider` | Проверенная identity/key purpose, без вывода raw key | Device-bound cryptographic operation или BLOCKED |
| `record_seal / record_open` | Проверка размеров, AAD, nonce и binding | AEAD tag проверен до публикации plaintext |
| `checkpoint_store` | Single owner, bounded read/write и resource limits | Explicit durable receipt либо AMBIGUOUS |
| `trusted_floor_provider` | Внешняя от replay защищённая монотонность | Verified generation, epoch, owner; при UNKNOWN — BLOCKED |
| `recovery_coordinator` | Только authenticated inputs, readback & marker | Один допустимый committed state или BLOCKED |
| `production_ack_gate` | Verified Bot API outcome и реальный I/O retirement | N2A persist-before-ACK, без direct M1 bypass |

## 6. Нефункциональные требования и безопасность

- **Память:** не помещать M1 snapshots, оба слота, payload и crypto buffers на стек задачи; получить фактический peak internal heap/PSRAM/task HWM при TLS до допуска в HIL. Нет dynamic allocation без ограничений.
- **Время:** конечные bounded timeouts, запрет блокировать callback/event loop длительными Flash writes; serial single owner storage task, отсутствие reentrancy.
- **Износ:** определить максимальный write rate, размер, erase cycles/ожидаемый срок, latency под нагрузкой; запрещена неоправданная запись на каждый poll без событий.
- **Секреты:** никаких ключей/токенов/паролей/account list в тестовых отчётах, UART, crash dumps, Git и облачных логах; RAM wipe секретов там, где это реально подтверждено, metadata без личных данных.
- **Отказ/наблюдаемость:** каждый DENY и AMBIGUOUS отражается в диагностике состоянием, без ложного ONLINE/«чисто». Нельзя отключить проверки ради скорости.
- **Совместимость:** не трогать C3, `main/main.c`, production `sdkconfig`, partition table до разрешённого hardware этапа. Вся новая логика offline/compile-only.
- **Поддержка:** есть versioned migration policy, несовместимую версию блокировать; factory reset только при отдельной owner-authenticated процедуре. Политика unattended recovery после потери ключа подлежит утверждению.

## 7. Этапность реализации и критерии готовности

| Подэтап | Результат | Evidence / завершение |
| --- | --- | --- |
| A. N1B2-ADR | Выбор root of trust, отдельного AEAD key и authoritative owner/device binding | Security/design review; нет неразрешённых P0 по key provenance |
| B. N1B2-host | Fail-closed store abstractions, fake provider, negative lifecycle tests | ASan/UBSan/Clang, source isolation, deterministic errors |
| C. N2B2-ADR | Versioned envelope, nonce/KDF, external monotonic floor и атомарный commit protocol | Reviewируемый wire spec + независимый oracle ДО кода |
| D. N2B2-host | AEAD authenticated mock/host и двухслотовый recovery + fault injection | Known-answer vectors, tamper/replay/partial write, no false ACK |
| E. SDK compile-only | ESP-IDF v5.5.6 adapter: supported APIs, guards, size/partition validation | `idf.py build size` PASS без вызовов из app_main |
| F. HIL-preflight (не выполнять сейчас) | Идентификация отдельной тестовой S3, backup/rollback/secure key custody | Отдельное разрешение на конкретные действия, evidence SHA-256 |
| G. HIL security & power cut | Реальное provision, secure readback, power cuts, restore, wear, rollback checks | Воспроизводимые 2+ независимые серии и независимый security review |

**Release gate:** N1B2/N2B2 production статус остаётся **BLOCKED**, пока нет доказанного key ownership, AEAD authenticated storage, anti-rollback policy, не обходящего N2A retry ledger, аппаратных security checks и разрешённых HIL с питанием.

## 8. Запреты на исполнение без отдельного разрешения

Этот документ не разрешает запускать `idf.py flash`, `erase-flash`, eFuse burn, `nvs_flash_generate_keys_v2` на физической плате, изменение `sdkconfig` production, запись новой partition table, reset/включение UART рабочих плат, чтение приватных dump/secret, конфигурацию Dahua, реальную отправку Telegram, включение auto-delete или Git push/merge. Разрешены только офлайн-исследование, создание документации, тестовых фикстур **без секретов** и локальные host/compile-only проверки при отдельном запросе на реализацию.

## 9. Проверяемые источники

**Реальный репозиторий:** `AGENTS.md`, `PRD.md`, `SECURITY_PRODUCTION_PLAN.md`, `docs/S3_N1B1_N2B0_OFFLINE_SPEC.md`, `docs/S3_N1B1_N2B0_OFFLINE_VERIFICATION.md`, `docs/S3_N2B1_OFFLINE_TECHNICAL_SPEC.md`, `docs/S3_N2B1_OFFLINE_VERIFICATION.md`; исходники перечислены в §1.

**Локальный ESP-IDF v5.5.6:** `components/nvs_flash/include/nvs_flash.h` (security config + secure init), `components/nvs_flash/Kconfig` (NVS XTS), `components/nvs_sec_provider/include/nvs_sec_provider.h` (HMAC scheme), `components/esp_hw_support/include/esp_random.h` (зависимость RNG от источника энтропии).

**Официальная документация Espressif (подходящая ветка v5.5, если точный URL 5.5.6 недоступен):**
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/security/flash-encryption.html
- https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/storage/nvs_flash.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/random.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/peripherals/hmac.html
- https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/security/secure-boot-v2.html (общая справка; проверять отличия от закреплённой версии)

**Дополнительные нормативные криптографические источники для выбора алгоритма:** NIST SP 800-38D (GCM/IV requirements), RFC 5116 (AEAD interface). Их применимость к конкретной реализации должна быть проверена до выбора backend.

## 10. Текущий статус

Этот документ — ТЗ и ограничения, а **не готовая реализация**. Offline N1B2/N2B2 не написаны и не тестировались в рамках этого документа; hardware/HIL/Flash/NVS/eFuse — NOT RUN. Приоритетная первая работа — N1B2-ADR (key provenance и защищённый rollback floor), без которого нельзя безопасно объявлять успех N2B2.
