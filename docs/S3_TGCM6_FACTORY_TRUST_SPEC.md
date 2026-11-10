# S3-TGCM6 — factory trust manifest и recovery/freshness model: ТЗ

Дата: 2026-11-05. Base eb64a7e (clean). Статус: OFFLINE DESIGN / NO PRODUCTION ADMISSION.

## Основание
Текущий ESP32-S3-N16R8/ESP-IDF v5.5.6 (SDK SHA 880a203ae603d08a94d06aa01e0d6761958e5e9e): ROM R1 фиксировал Secure Boot OFF, Flash Encryption OFF, SECURE_VERSION=0, KEY_PURPOSE_0..5 USER. KEY_PURPOSE USER не доказывает, что key block пуст. Текущий sdkconfig single-app/SB/FE/NVS Encryption OFF. TGCM4 compile-only, TGCM5 только статическая схема, всегда RELEASE_BLOCKED.

## Задача
1. Создать **шаблон** factory key-role manifest без реальных BLOCK_KEY индексов, секретов, идентификаторов плат, ключевых файлов или eFuse команд.
2. Проанализировать происхождение доказательств, read/write/purpose locks, последовательность factory операций и восстановление; составить требования к будущему **подписанному per-device manifest**, но не создавать его и не выдавать ему допуск.
3. Сформулировать ADR источника независимого anti-rollback floor для состояния Telegram owner/cursor/pause: критерии, варианты, невыполненные зависимости. Никакого ложного решения только за счёт HMAC/eFuse SECURE_VERSION.
4. Реализовать host-only валидатор шаблона и **модель** сравнения snapshot/floor; ни один из результатов не должен открывать release или network/writes.
5. Зафиксировать негативный oracle до кода, тесты и отчёт с точными командами.

## Контракт/инварианты
- Вход валидатора — только фиксированные локальные JSON в profiles/tgcm6 и текущие статические файлы TGCM5. Не принимать пути от аргументов/manifest; не вызывать serial/esptool/espefuse/flash/сетевые действия.
- Всегда release=BLOCKED. Коды CLI: 0 для корректного offline-шаблона, 2 для нарушения схемы/инвариантов, 3 при явном --require-release.
- Шесть *символических* ролей: 1 XTS_AES_128_KEY, 2 независимые HMAC_UP, 3 SECURE_BOOT_DIGEST0/1/2. Назначения BLOCK_KEY и истинная занятость отсутствуют. Для XTS/HMAC требовать read/write/purpose locks в будущем; SB digests **не** read-protected.
- KEY_PURPOSE USER/пустота, реальные hardware flags, customer IDs, hash ключа, signing key и approvals не записываются в шаблон. Даже заполненный оператором JSON не может стать доказательством физического состояния.
- Recovery: (a) snapshot отсутствует/невалиден => STOPPED; (b) нет **независимого** floor => STOPPED; (c) snapshot generation < floor => ROLLBACK_DETECTED_MODEL; (d) > floor => UNANCHORED_FUTURE_MODEL; (e) равен floor и mock authenticated => MODEL_MATCH, **всё равно STOPPED**.
- Flash/NVS floor, firmware SECURE_VERSION, время/MAC/CRC/простая подпись старого снимка не считаются independent floor.
- Модель получает synthetic/mock floor и synthetic authentication, никогда не проверяет реальный secure element/сервер/AEAD. Если скомпрометированы snapshot и floor, совпадение ничего не доказывает.
- Factory pipeline и recovery workflow остаются документацией. Ни один шаг не управляет устройством и не активирует существующие TGCM4 service/FR-11.

## Критерии приёмки
- ТЗ, ADR и негативные тесты сохранены до валидатора отдельным Git-коммитом.
- Статический шаблон проверен, негативные данные (назначенный блок, притворное доказательство, неверные lock roles, дубликаты/лишние поля, floor во Flash, rollback, partial write) обрабатываются строго по oracle.
- Сохранена семантика TGCM5 RELEASE_BLOCKED; не изменены firmware, sdkconfig, partitions и TGCM1–4.
- Фактические команды проверки, FAIL/ограничения, файлы и Git clean после фиксации документированы.
- Никаких физических операций, reset, serial, Flash/NVS/eFuse, USB, Dahua, Telegram.

См. docs/S3_TGCM6_FLOOR_RECOVERY_ADR.md, docs/S3_TGCM6_TEST_ORACLE.md.
Источники: официальный локальный ESP-IDF v5.5.6 components/efuse/esp32s3/esp_efuse_table.csv (SECURE_VERSION 16 бит, шесть KEY blocks), документация Espressif:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/security/flash-encryption.html
https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/ota.html
https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32s3/security/secure-boot-v2.html
https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_encryption.html
