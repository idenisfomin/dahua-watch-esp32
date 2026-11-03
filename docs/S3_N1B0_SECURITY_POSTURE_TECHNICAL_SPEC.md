# S3-N1B0 — аппаратный security-preflight (ТЗ и независимые критерии)

Дата: 2026-11-03. Статус: до реализации. Ветка `lab/s3-n1b-hw-posture-gate`.

## Область и доказательство

Цель — добавить **неактивный** fail-closed security-preflight в ESP-IDF v5.5.6,
не включающий ключи, NVS, OTA, pairing, сетевой transport или реальные секреты.
Это предварительный подэтап N1B, **не** реализация защищённого хранилища.
`app_main` остаётся диагностическим; никакого изменения Flash/eFuse.

Текущая конфигурация S3: Secure Boot, Flash Encryption и NVS Encryption выключены.
По чтению SDK: esp_secure_boot_enabled() и esp_get_flash_encryption_mode()
имеются в bootloader_support. ESP-IDF headers/config отдельно сверить сборкой.

## Контракт

1. Каждая необходимая предпосылка типизирована как UNKNOWN, NO, YES;
   другие значения считаются ошибочными, никогда не трактуются как YES.
2. Для разрешения *логической модели* нужны одновременно:
   - включённый Secure Boot v2 (подтверждённый runtime);
   - Flash Encryption включён в RELEASE mode;
   - NVS Encryption реально инициализирована;
   - проверен защищённый источник ключа и исключён fallback;
   - подтверждён доверенный owner/authenticated provisioning;
   - прошли защищённое чтение/проверка целостности конфигурации.
3. Проверка возвращает точную причину отказа в фиксированном порядке;
   при отсутствии evidence или конфигурации отказ без побочных эффектов.
4. SDK-зонд может подтверждать только то, что действительно проверил:
   runtime Secure Boot и Flash Encryption, compile-time capability.
   При выключенной NVS Encryption — NO; при включённой, но до secure-init
   — UNKNOWN. Key source, trusted owner и storage readback — UNKNOWN.
5. Никакого production ALLOW из одного лишь SDK-зонда:
   непроверенные условия не могут автоматически стать YES.
6. Секреты и аппаратные ключи не передаются в этот компонент; данные
   структуры — только 7 аттестационных состояний.
7. Не вызывать и не интегрировать security gate в app_main до отдельной
   разработки owner/secure NVS backend. Никаких записей в NVS/eFuse.

## Независимый oracle (зафиксирован до кода)

- null pointer => DENY_INVALID.
- Все поля UNKNOWN => DENY_SECURE_BOOT.
- Все YES => ALLOW_MODEL; для каждого из 7 полей по очереди NO/UNKNOWN
  => соответствующий DENY, остальные поля остаются YES.
- 0x02, 0xFF в любом поле => DENY_INVALID независимо от остальных.
- Последовательность UNKNOWN→YES меняет решение только когда последнее
  необходимое поле стало YES; возвращение в NO/UNKNOWN отзывает ALLOW.
- Никаких сетевых функций, mbedtls ключей, NVS/write/erase, повторов.
- Host ASan/UBSan, Clang Analyzer, отрицательный SDK config gate,
  ESP-IDF compile-only, ELF isolation, все прежние 19 host runners.
- HIL, полное N1B, production Secure Boot/NVS/Flash/OTA: NOT RUN.

## Критерии приёмки и откат

Код и тесты только в firmware/esp32s3/main и tests/host; C3, app_main,
SDK config, partition table, Flash и секреты не меняются. `git diff --check`,
изолированная сборка и регрессии обязательны. При ошибке commit не делать,
исследовать причину и сохранить исходное состояние Git без принуждения тестов.
