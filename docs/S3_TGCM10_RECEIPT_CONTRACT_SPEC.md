# S3-TGCM10 — контракт свидетельства свежести (ТЗ)

Дата: 2026-11-05. База d204f2d. Статус: OFFLINE ONLY / PRODUCTION BLOCKED.

## Проверенная исходная точка
ESP-IDF v5.5.6 SHA 880a203ae603d08a94d06aa01e0d6761958e5e9e; ESP32-S3, single-app, SB/FE/NVS Encryption в sdkconfig выключены. TGCM9 — host-only, не код прошивки. Firmware SECURE_VERSION в ESP-IDF защищает версию приложения, а не owner/cursor/pause. Microchip ATECC608B-TNGTLS: 2 счётчика с верхней границей 2,097,151, возможен скачок при потере питания; счётчики не привязаны к ключам. Простой I2C counter read не является аутентифицированной привязкой поколения к payload. Не подтверждён аппаратный продукт с подходящим атомарным protocol.

Источники:
- https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/ota.html
- https://onlinedocs.microchip.com/oxy/GUID-59F7F830-64CA-4EE1-A21D-C5745DEC9509-en-US-2/GUID-EABA157C-F433-421D-ADC3-EC4B495E96FB.html
- https://onlinedocs.microchip.com/oxy/GUID-59F7F830-64CA-4EE1-A21D-C5745DEC9509-en-US-2/GUID-FED15817-0399-4A58-AE2A-37A7BE3FDADC.html

## Scope
Только stdlib-only offline HMAC-SHA256 demo. Тестовый mock issuer формирует MAC над domain/version, synthetic device ID, mock witness ID, SHA-256 snapshot, generation, floor_generation и 32-byte challenge. Verifier проверяет exact context, nonce, digest, generation/floor и constant-time MAC. Конкретный secure element или hardware-proof не реализуется. Это не production wire ABI.

Схема: canonical serialization с domain separation и фиксированными размерами; идентификаторы только ASCII [A-Z0-9_-], 1..64 bytes; challenge 32 bytes; digest/MAC 32 bytes; generations uint64 от 1 до 2^64-1; snapshot 1..4096 bytes. Отклонять неканонические types/sizes до криптоопераций. Секреты настоящих устройств, ключи, токены, board IDs и API запрещены.

## Инварианты
1. Любой результат содержит STOPPED, NO_POLL, NO_DELETE, NO_ACK, RELEASE_BLOCKED, SYNTHETIC_ONLY. MAC_MATCH/ MODEL_MATCH — проверка вычислений, не admission.
2. Верный MAC не доказывает аппаратный независимый floor и не запрещает replay старого снимка вместе со старым floor; без физически защищённого свежего challenge также возможен replay receipt.
3. Counter jump/lag, состояние pending, partial write, повреждение snapshot, mismatch context/challenge/identity/key => STOPPED; никаких auto-repair/auto-resume.
4. Mock witness key — только test fixture в RAM; не производственный key custody, нельзя записывать его в Git. Никаких serial, network, NVS, Flash, eFuse, Telegram, Dahua, scripts для устройства.
5. Код TGCM10 никак не связан с app_main; TGCM1–9 сохраняют поведение; никакие hardware security flags не меняются.

## Acceptance
Сначала separate Git commit ТЗ/негативного oracle до реализации. Затем host-only Python module/tests, включая tamper, replay, malformed types, wrong nonce/device, domain, generation/floor mismatch, source rollback limitation и отсутствие release. Реальная регрессия TGCM5–9/autopilot, TGCM4 sanitizer и диагностический idf.py build/size при доступном Mac. Документировать SELF security review, точные команды, фактические PASS/FAIL и NOT RUN. Без устройства.
