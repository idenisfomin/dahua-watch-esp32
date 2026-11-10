# NP-09 — H01/H02: аппаратный preflight и восстановление ESP32-S3 (2026-11-07)

**Статус:** H01 VERIFIED для конкретной подключённой диагностической S3;
H02 HIL PASS в одном ограниченном synthetic single-loop сценарии;
H03 NOT VERIFIED; H04–H11 NOT RUN; H13 OUT OF SCOPE;
PRODUCTION BLOCKED.

## 1. Разрешение, исходная точка, ограничения

- Владелец 2026-11-07 явно разрешил действия с платой после обсуждения
  H01–H03 NP-09. Выполнен только лабораторный app-only HIL и восстановление.
  Не было erase-flash, **записи eFuse**, активации Secure Boot/Flash Encryption,
  NVS writes, OTA, Wi-Fi, Dahua или Telegram; выполнено только
  чтение ROM security-info и параметров Flash.
- Исходный Git: `lab/np09-hil-preflight-20261106`, HEAD `da997b8`,
  clean. До испытаний прочитаны `AGENTS.md`, профильные материалы NP-09,
  исходники custom loop и ESP-IDF v5.5.6.
- Лабораторный эксперимент: `experiments/np09/hil_probe.c` +
  NP-06/NP-08, без работающего TCP/TLS или FreeRTOS worker task.
  Конфигурация производственной/диагностической S3 не менялась.

## 2. H01 — реальная плата, файл резервной копии и layout

- На Mac выявлен единственный доступный USB-UART порт с
  device alias `mac-usb-serial-1`. Открытых держателей не было.
  Уникальные номера USB/MAC в этот отчёт не внесены.
- Пассивный UART 115200 с DTR/RTS false, 9 секунд:
  4556 байт, признаки `Dahua Guard S3: PSRAM diagnostic`,
  ESP-IDF v5.5.6, один признак ROM boot. Открытие UART **могло
  вызвать reset**, причинность не доказана. Не записывались команды.
- Реально выполнены **read-only** ROM `get_security_info` и `flash_id`
  через esptool.py v4.12.0 (`--chip esp32s3 --no-stub`).
  Определено: ESP32-S3 rev v0.2, Flash 16 МБ,
  Secure Boot Disabled, Flash Encryption Disabled,
  SPI_BOOT_CRYPT_CNT=0. Эти команды использовали default-reset /
  hard-reset, физические сбросы были.
- Считано `0x0..0x10ffff` (1 114 112 байт) через
  `esptool read_flash` в закрытый каталог
  `~/esp/device-backups/np09-h01-20261107/`, права 0700,
  backup 0600. Данные не передавались в Git/чат.
- Прочитана таблица разделов, независимая проверка ESP-IDF
  `gen_esp32part.py --flash-size 16MB` **PASS**.
  Разделы: `nvs` 0x9000/0x6000, `phy_init` 0xf000/0x1000,
  `factory` 0x10000/0x100000. MD5-запись 0xEBEB принята.
  Первая рукописная попытка разбора ошибочно остановилась на
  MD5-записи; ошибка была именно во вспомогательном парсере,
  а не в Flash/разметке.
- Из свежей копии выделено исходное приложение
  размером 1 048 576 байт. Его SHA-256:
  `900b4254cb5947cad7727648f4fd8e63d1c73f062ad1fea214e053e72f19fc2f`.
  **Полное совпадение** с ранее верифицированным заводским
  образом в `docs/T201H_ESP32S3_HIL_REPORT.md`.
  Это подтверждает возможность побайтового восстановления
  текущего заводского приложения, но не полную идентичность
  всех 16 МБ Flash прежнему устройству.

## 3. H02 — контроль сборки, запись и физический запуск

- Локальный SDK: ESP-IDF v5.5.6, commit
  `880a203ae603d08a94d06aa01e0d6761958e5e9e`.
  Изолированная `idf.py` сборка
  `experiments/np09/idf/build_h01_16mb/` **PASS**,
  отдельные `SDKCONFIG` и `SDKCONFIG_DEFAULTS` в `/tmp`.
  `CONFIG_NP09_HIL_AUTORUN=y`, target `esp32s3`,
  `CONFIG_ESPTOOLPY_FLASHSIZE=16MB`, single-app partition,
  DIO/80MHz. Не менялись tracked `sdkconfig` или
  существующие default / opt-in сборки.
- Подтверждены linked `app_main` и `np09_hil_run`.
  Тестовый app.bin 202032 байта при `factory` 1048576 байт.
  SHA-256 тестового бинарника:
  `6d3fe38c97996710166993bde24ec899ad593e6e35fdf1e8a33b0b1f5fd47dde`.
  `esptool image_info`: checksum **valid**, validation hash **valid**.
  Сгенерированная таблица разделов побайтно совпала
  с реальной таблицей по всем 3072 байтам файла.
- Физически выполнена **одна app-only запись**:
  `esptool write_flash --flash_mode dio --flash_freq 80m
  --flash_size 16MB 0x10000 <np09_hil_preflight.bin>`.
  Запись **PASS**, затем отдельная
  `esptool verify_flash 0x10000 <np09_hil_preflight.bin>`
  **PASS**. Загрузчик, таблица разделов и NVS
  не были целью записи.
- После фактической загрузки через UART получено
  **10/10 NP09 записей**: BEGIN, METRIC(before), open,
  post, dispatch (hits=1, callback_owner=1), park,
  stop, retire, METRIC(after), END(result=pass,hits=1).
  `validate_transcript.py` => `TRANSCRIPT_SCHEMA_OK
  (NOT_HIL_VERIFIED)`. Физическое происхождение
  подтверждалось отдельными read-only ROM/Flash проверками,
  app hash и ограниченным serial capture — сам парсер
  происхождение лога не устанавливает.
- Наблюдаемые метрики одного запуска:
  heap_internal 379724 → 379724 байт;
  heap_total 387512 → 387512;
  heap_min_total 387512 → 387076;
  largest_internal 319488 → 319488;
  stack_free 1928 → 1928 байт.
  Эти значения НЕ доказывают отсутствие утечек в stress/real network.
- Точный тестовый код не подключает Wi-Fi, Telegram, Dahua,
  операции с Flash/NVS/eFuse/OTA и не создаёт сетевой worker.

## 4. Обязательный rollback и независимый readback

- После H02 **немедленно восстановлено исходное приложение**:
  `esptool write_flash --flash_mode dio --flash_freq 80m
  --flash_size 16MB 0x10000 <preflash_app_0x100000.private.bin>`.
- `write_flash` **PASS**; независимый
  `verify_flash 0x10000` для **1 048 576 байт — PASS**.
  Исходный app SHA-256 точно совпадает с исторически
  проверенной копией (см. H01).
- После восстановления пассивный UART 115200 повторно подтвердил
  запуск `Dahua Guard S3: PSRAM diagnostic` и ESP-IDF v5.5.6.
  Признак ROM boot обнаружен; возможен reset от UART-open.
- Дополнительное **физическое read_flash 0x0 0x10000**
  подтвердило **побайтовое совпадение 65536 байт**
  с предтестовой копией области bootloader+partition+NVS+PHY.
  Таким образом в пределах проверенной области отсутствуют
  изменения после app-only HIL.
- Защищённые бэкапы остались на Mac вне репозитория с ограниченным
  доступом. Секреты и сырые device logs не публиковались.
  Синтетический NP09 UART-фрагмент сохранён отдельно с mode 0600.

## 5. Незакрытые критерии и security review

- **H03 NOT VERIFIED:** в H02 зарегистрирован один callback
  в правильной задаче и успешно выполнены STOP/RETIRE, но не было
  преднамеренного позднего producer/callback после STOP.
  Нельзя утверждать общий callback-quiescence barrier,
  safe concurrent cancellation или отсутствие late callbacks.
- **H04–H11 NOT RUN:** параллельные producer, overflow,
  SDK OOM, race STOP/callback, power-cut, watchdog
  и многократная нагрузка требуют отдельного oracle/плана.
- **H13 BLOCKED / OUT OF SCOPE:** реальный lwIP/HTTP/TLS
  на этой прошивке отсутствует; никакого evidence сетевого release.
- **Production BLOCKED:** Secure Boot, Flash/NVS Encryption OFF,
  single-app, доверенная защита от полного rollback неизвестна,
  нет Wi-Fi admission, заверенного durable cursor,
  фактического Dahua read-only и Telegram end-to-end.
  Хостовая модель NP-09 не открывает network admission.
- Нельзя считать один физический пробег доказательством безопасности
  приложения, реального FreeRTOS worker join или всех race conditions.
  Статический самопроверочный audit не заменяет независимый review.

## 6. Результат

**H01 READONLY CHIP/FLASH/BOOT/PARTITION/BACKUP PASS.**
**H02 ONE-SHOT SYNTHETIC CUSTOM LOOP DEVICE PASS.**
**ROLLBACK/VERIFY/BOOT/NON-APP READBACK PASS.**
**H03 NOT VERIFIED, H04–H11 NOT RUN, PRODUCTION BLOCKED.**

Следующий безопасный этап: независимый oracle H03 для
позднего producer после STOP, затем минимальная fault-injection
доработка NP-09, host-regressions и отдельный ограниченный
HIL-повтор на лабораторной S3. Не переносить текущий
`np08_sdk_teardown()` как доказательство TCP/TLS release.
