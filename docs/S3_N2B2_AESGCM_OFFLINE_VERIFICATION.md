# S3-N2B2 — host AES-256-GCM + two-slot checkpoint: фактическая верификация

**Дата:** 2026-11-03
**Статус:** **HOST+COMPILE-ONLY PASS; PRODUCTION SECURE STORE BLOCKED; HIL NOT RUN**.
**База:** чистая `lab/s3-n1b2-host-model-20261103`, HEAD `2548ac4`; новая локальная ветка `lab/s3-n2b2-aead-host-20261103`. Отдельный doc-first коммит `6f44275` с ADR + oracle.

## ТЗ до кода

`docs/S3_N2B2_AESGCM_HOST_ADR.md` — экспериментальный format V2,
AES-256-GCM 96-bit nonce, 128-bit tag, 80-byte authenticated AAD,
two-slot alternating commit с отдельным AEAD marker. Payload — строго
canonical N2B1. `docs/S3_N2B2_HOST_TEST_PLAN.md` — отдельные C01–C25
oracle, дополняющие исходные N1/N2 критерии. Исходный N2B1 V1 **не изменён**.

`trusted_floor`, durable nonce allocation, hardware key provenance,
owner/device authentication и истинный durable write **не выбраны/не реализованы**:
**никаких заявлений о криптографической защите от rollback в production**.
Поддельный whole-Flash + whole-fake-floor replay **проходит host-модель**,
чем демонстрируется реальный ограничитель (не ошибка в test oracle).

## Добавленные файлы

- `firmware/esp32s3/main/s3_n2b2_envelope.h/.c` —
  bounded canonical wire V2 (максимум 27 912 байт), шифрование и
  authenticated open через injected AEAD callbacks; zeroize scratch
  при auth/shape ошибке; binding owner/device/key/slot/epoch/gen/kind.
- `firmware/esp32s3/main/s3_n2b2_tx.h/.c` —
  single-owner host-only model с портами read/write/erase marker,
  резервирования nonce и read/advance external floor; anti-replay
  policy G==floor, canonical marker commitment, readback перед
  committed. Ошибки -> sticky BLOCKED. Протокол предварительно
  стирает старый marker alternate slot и проверяет его отсутствие,
  иначе power-cut мог бы ошибочно объявить PREPARED повреждённым.
- `firmware/esp32s3/main/s3_n2b2_mbedtls.h/.c` —
  compile-only адаптер к штатному Mbed TLS ESP-IDF v5.5.6
  (`mbedtls_gcm_crypt_and_tag` только для seal,
  `mbedtls_gcm_auth_decrypt` для обязательной проверки tag).
  Ключ **НЕ создаётся**, не хранится в исходниках и не привязан к eFuse.
- `firmware/esp32s3/tests/host/test_n2b2_aead_tx.c`,
  `run_n2b2_aead_tx.sh` — OpenSSL EVP AES-256-GCM host
  (не самописная криптография), публичный known-answer test,
  corrupted header/tag/ciphertext, 12 fault variants, generation/floor
  rollback tests, mixed PREPARED/COMMITTED и 10 000 mutations.
- `firmware/esp32s3/main/CMakeLists.txt` — 3 объекта компилируются
  как часть компонента, но `main/main.c` **не** вызывает их.
- `tools/s3_autopilot.py` — добавлен один проверенный runner в
  статический whitelist; `tools/test_s3_autopilot.py` —
  обновлено точное количество 23→24, без ослабления остальных тестов.

## Реально выполненные проверки

| Проверка/команда | Измерение / результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_n2b2_aead_tx.sh` | PASS, известный AES-256-GCM vector; C03–C24 (частичное покрытие), 10 000 mutations, 12 fault variants, zero false ACK; ASan+UBSan и Clang Analyzer |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | 19/19 PASS |
| `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | **25/25 PASS**, 24 host runners + ESP-IDF v5.5.6 `reconfigure/build/size` |
| `git diff --check` | PASS, before final commit |
| Linker `xtensa-esp-elf-nm -C firmware/esp32s3/build/dahua_guard_s3_lab.elf` | 0 symbols containing `s3_n2b2_`: compile-only objects, нет runtime activation |
| 3 N2B2 compiler objects in `build/esp-idf/main` | Найдены реально |
| Размер diagnostic firmware по autopilot JSON | **204 720 байт** |
| `sizeof(s3_n2b2_workspace_t)`, **host x86_64** | 141 248 байт; `sizeof(s3_account_monitor_t)` = 28 736 байт; это НЕ ESP32 runtime HWM |
| Текущий `sdkconfig` | Secure Boot/NVS Encryption/Flash Encryption отключены |
| Physical ESP32, UART, eFuse, NVS/Flash writes, Telegram, Wi-Fi, Dahua | **NOT RUN** |

Итоговый локальный JSON:
`build/s3-autopilot/report-20261103T165406Z-14948.json`.
В нём `overall=PASS`, 25/25, `hardware_hil=NOT_RUN`,
`firmware_binary_bytes=204720`. Отчёт/секреты/дампы не добавлялись в Git.
Host-приёмка относится **только к API/моделям**, но не к physical durability.
Отдельное падение тестовой фикстуры при инъекции `F_MARKER_READ`:
исторический флаг предыдущей транзакции ошибочно относился к новой;
исправлена область fault injection, после чего всех ожидаемых состояний
достигли без изменения oracle. Входное требование stale marker
при power-cut после перезаписи alternate slot реализовано через
`erase_marker`, с отдельной проверкой третьей генерации.

## Самопроверка безопасности, НЕ независимый аудит

- **P0:** нет hardware/device-bound AEAD key purpose, key rotation,
  protected owner identity и независимых nonce allocator/floor.
  Наличие 16-byte tag не доказывает защита от replay старого
  аутентичного Flash snapshot. Целый снимок с fake floor откатывается.
- **P0:** fake `read_floor`, `advance_floor`, `erase_marker` и
  `write` не являются атомарными долговечными API ESP-IDF.
  `MODEL_COMMITTED` нельзя передавать в production N2A ACK.
- **P0:** N2B1 не содержит M2B retry budget/inflight/ticket ledger.
  Delivery exactly-once не обеспечивается; reboot может повторить
  неопределённо доставленное Telegram-уведомление.
- **P1:** host workspace 141 248 B; на ESP32-S3 статический internal
  heap/PSRAM/stack под Wi-Fi+TLS, IO latency и wear не измерены.
- **P1:** собственный CBC/GCM не написан, но MbedTLS ESP-IDF здесь
  только compile-only. Верификация на чипе, cross-provider KAT,
  debug/CoreDump key wipe, физическое чтение encrypted Flash
  и key anti-exfiltration ещё не проводились.
- **P1:** metadata device/owner/key/gen/slot остаются в
  authenticated **незашифрованном** header; допустимость
  псевдонимных ID и privacy policy требуют отдельной оценки.
- **P1:** не реализованы реальная NVS partition layout, двухслотовый
  durable marker protocol, secure backup/restore и OTA migration.

Тестовые AES-ключи, nonce и floor синтетические. Отсутствие совпадений
в ограниченном secret-pattern scan не доказывает отсутствие всех секретов.
Самопроверка и unit-тесты **не независимый security review**.

## Текущий вывод и переход к Dahua

**N2B2-host crypto/transaction = DONE (только offline/compile-only).**
**N2B2 production durable+authenticated = BLOCKED** по P0 выше.
Без HIL нельзя говорить «завершён защищённый хранилищный этап» целиком.
Ни одного рабочего клиента/бинарника/секрета не модифицировано.

Следующий самостоятельный этап возможен как **первый разрешённый
read-only контрактный тест Dahua**, не как включение полного мониторинга:
проверить точную прошивку лабораторного DHI-XVR5104C-S2, транспорт
HTTPS/TLS, реальную поддержку `global.login` и
`userManager.getUserInfoAll`, ограничение прав и полноту ответа.
HTTP+MD5 challenge-response в общей сети нельзя объявлять безопасной
аутентификацией. Требуется отдельный контролируемый сегмент
или документированное согласие на остаточный MITM-риск, минимально
привилегированный тестовый аккаунт, без передачи паролей в chat/Git.
Auto-delete остаётся OFF.
