# S3-TGCM5 — offline production-intent profile / ТЗ

Дата: 2026-11-05. База: 3552b8e; исходная ветка audit/s3-rom-security-read-20261105.
Статус: DESIGN / OFFLINE ONLY. Никакого допуска к production и никаких операций с устройством.

## Проверенная отправная точка
- ESP-IDF v5.5.6, ESP32-S3-N16R8. Текущий firmware/esp32s3/sdkconfig: single-app, SB/FE/NVS Encryption выключены.
- ROM R1: Secure Boot OFF, Flash Encryption OFF, SECURE_VERSION=0, KEY_PURPOSE_0..5=USER; USER не доказывает незаписанность BLOCK_KEY.
- TGCM4 owner/recovery — host/compile-only; app_main диагностический. XTS/NVS CRC не обеспечивают AEAD/защиту от rollback полного корректного снимка.
- Для действий с eFuse, Flash, reset, NVS требуется новое отдельное разрешение. Прошлое R1 разрешение не распространяется на R2/R3.

## Область TGCM5
1. Разделённый от сборки JSON production-intent, не содержащий секретов, идентификаторов конкретных плат или ключей.
2. Кандидат таблицы разделов для 16 MiB и двух OTA-слотов, не подключённый к CMake/sdkconfig.
3. Эскиз распределения шести ролей eFuse без назначения BLOCK_KEY индексов, записи eFuse или предположения об их пустоте.
4. Чисто host-side валидатор консистентности с отказом в release независимо от результатов статического анализа.
5. Независимый oracle негативных сценариев, Python unit-tests, раздельный отчёт о реально выполненных командах.

## Инварианты (P0)
- Профиль всегда candidate_only; все device/write/release разрешения false. Любая попытка выставить true должна приводить к ошибке валидации.
- Вывод валидатора допускает STRUCTURE_VALID / RELEASE_BLOCKED; никогда RELEASE_ALLOWED. При структурной ошибке STRUCTURE_INVALID / RELEASE_BLOCKED.
- Ключевых ролей максимум 6. XTS_AES_256 занимает 2 блока, XTS_AES_128 — 1. Роли HMAC для NVS и enrollment разделены. Три SB-digest — пример потенциальной ротации, не готовый provisioning-manifest.
- Обозначенный read-protection секретных HMAC/Flash XTS, неизменяемость purpose и отсутствие read-protection у SB public digests — только требования к будущему factory manifest.
- Разделы не перекрываются и укладываются в 16 MiB. OTA app offsets кратны 0x10000; otadata 0x2000; есть guard_sec(data,nvs), два ota слота без factory/test. Таблица расположена в 0x10000: её размер 0x1000, место под загрузчик требует отдельной проверки реальным signed bootloader.
- guard_sec — отдельная NVS partition, должна открываться existing-only HMAC NVS provider после проверенного secure init; NVS нельзя ошибочно считать защищённой флагом flash encrypted.
- Firmware anti-rollback посредством SECURE_VERSION предотвращает лишь запуск уязвимой версии firmware, не откат owner/cursor/pause. До отдельного trust anchor / floor ADR production BLOCKED.
- Результат не является подтверждением работоспособности подписанного OTA, startup после первого запуска, сетевого восстановления, key custody, физического BOOT или power-cut.

## Внешние зависимости допуска
Factory key-slot inventory + проверка пустоты/назначения и read/write locks, подпись и custody, OTA/recovery дизайн, независимая свежесть состояния, physical/coordinator/stop-drain, FR-01 transport retirement, HIL и отдельные разрешения. Ни один boolean в JSON не заменяет эти доказательства.

## Измеримая приёмка TGCM5
- Статическая схема проходит host-validator, команда завершается кодом 0 и явно говорит RELEASE_BLOCKED.
- Все отрицательные примеры (лишний слот, неправильная разметка/перекрытие/отсутствие guard_sec/OTA, попытка release) отвергаются.
- Стандартный ESP-IDF gen_esp32part разбирает candidate CSV в offline-режиме (не прошивка).
- Текущая ESP-IDF диагностическая сборка/состояние остаётся без изменений.
- Тесты и результаты привязаны к конкретным командам в отдельном отчёте.

Документация: docs/S3_TGCM5_KEY_OTA_ARCHITECTURE.md, docs/S3_TGCM5_TEST_ORACLE.md.

Источники ESP-IDF v5.5.6:
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-guides/partition-tables.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/security/flash-encryption.html
- https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/system/ota.html
- https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/security/secure-boot-v2.html
