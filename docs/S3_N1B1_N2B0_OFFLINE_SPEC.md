# Dahua Guard S3 — N1B1 + N2B0: ТЗ и независимые критерии

Дата: 2026-11-03. Ветка: `lab/s3-n1b1-n2b-offline`.

## Границы

Нет разрешения на программирование Flash/eFuse, реальное provisioning,
отключение работающего монитора или изменения аккаунтов Dahua.
Текущая S3 ESP-IDF v5.5.6: Secure Boot, Flash Encryption, NVS Encryption
выключены; `main.c` — только PSRAM-диагностика.
Все изменения на этом этапе OFFLINE/compile-only. HIL NOT RUN.

## N1B1: production secure-store dependency gate

Цель: создать точный ESP-IDF adapter, который **не** генерирует ключи,
не имеет plaintext fallback, не проводит implicit key provisioning,
не включается из `app_main`. Использовать только задокументированные
nvs_sec_provider_register_hmac(), nvs_flash_read_security_cfg_v2(),
nvs_flash_secure_init_partition(), nvs_sec_provider_deregister().
Аппаратные prereqs: Secure Boot v2; Flash Encryption RELEASE;
CONFIG_NVS_ENCRYPTION и выбранный HMAC provider; заранее подготовленная
защищённая eFuse HMAC key и NVS partition.
Не выводить ключи/пароли в логи; очищать временные `nvs_sec_cfg_t`.
Никакой fallback на `nvs_flash_init` или `generate_keys_v2`.
Функция `prepare` только инициализирует store и возвращает статус,
**не** разрешает соединения с сетью, не подтверждает owner identity
и не предоставляет автоматические операции удаления.
Поскольку `secure_init_partition` может изменить Flash при внутреннем
обслуживании NVS, adapter НИКОГДА не запускать на физической плате
без отдельно разрешённого HIL и recovery.

N1B1 oracle: в текущей disabled Kconfig конфигурации всегда возвращается
NOT_SUPPORTED и не вызывает записывающих функций. В production path
ошибка boot/release mode/provider registration/read-keys/secure-init
возвращает ошибку, но НИКОГДА не переключается на plaintext NVS.
Вызов `generate_keys_v2` отсутствует в исходнике и ELF.

## N2B0: crash-safe commit protocol model, НЕ durable backend

Цель: отдельно от существующего M1/M2A/M2B-1 спроектировать минимальный
single-owner model двух слотов с версиями generation, owner epoch,
authenticated digest и barrier между STAGED и COMMITTED.
Хранилище в host-тестах — mock; MAC/HMAC не подменять CRC.
Опорная граница для будущего ESP-IDF: authenticated encryption,
атомарно читаемые записи слотов и verified commit record в Flash,
внешний защищённый anti-rollback generation floor.

N2B0 oracle:
- только 2 слота, начальное состояние empty; generation=0 запрещён;
- запись slot только при generation>trusted floor, slot verified,
  уникальный monotonic generation, не UINT64_MAX;
- pre-commit power loss => старое committed состояние сохраняется;
- commit/write ACK lost => BLOCKED, не повтора записи вслепую;
- conflicting/corrupted committed generation => BLOCKED;
- recovery ни при каких условиях не снижает trusted floor;
- stale generation, wrong owner epoch, malformed tags => BLOCKED;
- ambiguous write/corruption означает отказ от продвижения baseline;
- любой `false` в mock I/O/verification блокирует публикацию.
- не публиковать plaintext sensitive payload в фикстурах.
- M1→M2B напрямую до этого шага остаётся неподключённым;
  N2B0 — предварительная модель, не гарантирует power-cut на ESP.

## Проверки

- Независимые хост-тесты до/после с ASan/UBSan, негативные fault injection,
  Clang Static Analyzer, ESP-IDF v5.5.6 reconfigure/build/size.
- Регрессии существующих S3/FR01 suite, Git diff --check, проверка C3/main.c.
- Actual HIL, Telegram/Dahua over network, Wi-Fi AP cycling, Secure Boot/NVS/
  eFuse/OTA, power-cut Flash: NOT RUN; отдельное действие/разрешение.
