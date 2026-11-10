# STATUS — текущее подтверждённое состояние
Дата: 2026-10-29. Назначение: фиксировать доказательства, не подменять их планами.

## Проверено при подготовке документации
- Открыт реальный каталог /Users/getapp/Projects/dahua-watch-esp32 на подключённом Mac.
- Прочитаны README.md и SECURITY_PRODUCTION_PLAN.md.
- Обнаружены DahuaWatchC3/DahuaWatchC3.ino и DahuaGuardC3/DahuaGuardC3.ino, configure.py, журналы, сборки и дамп Flash C3.
- Просмотрены объявления функций обеих прошивок и логика guardGetUsers/guardDeleteVerified/checkUsers/guardArm в DahuaGuardC3.
- В C3-коде используются Arduino, WiFi, HTTPClient, WiFiClientSecure, Preferences, ArduinoJson и MD5Builder.
- В guard-версии есть чтение списка пользователей, allowlist, оповещение, операция удаления с проверкой до/после и явная команда arm. Это описание исходников, НЕ результат проверки работы на Dahua.
- При первоначальной проверке git status сообщил «not a git repository»; затем Git был локально инициализирован; актуальный remote и публикация отражены в разделе Git.
- Созданы шесть корневых документов проекта: AGENTS.md, PRD.md, ARCHITECTURE.md, TASKS.md, DECISIONS.md, STATUS.md.

## Ранее зафиксировано в README.md (не перепроверялось в этой сессии)
- README сообщает о сборке/загрузке на ESP32-C3 2026-10-24 и успешной USB-команде status.
- README прямо указывает, что онлайн-проверка на рабочем Dahua на момент записи отсутствовала.
- README предупреждает о plaintext NVS, незащищённом Dahua HTTP и возможности пропуска Telegram-событий.
Эти записи — сведения старого отчёта, а не доказательство исправности S3.

## Новое устройство ESP32-S3
- Пользователь сообщил о покупке ESP32-S3-N16R8.
- Фото платы: маркировка ESP32-S3-N16R8, два USB-C, RST/BOOT, CH343P.
- Фактически установлена связь с ESP32-S3 по USB-UART через /dev/cu.USB_SERIAL_REDACTED на Mac (VID 0x1A86, PID 0x55D3).
- esptool v5.6.0 --no-stub chip-id: ESP32-S3 (QFN56), rev v0.2, crystal 40 MHz, diagnostic features: Embedded PSRAM 8MB (AP_3v3). MAC-адрес не записывается в документацию.
- esptool v5.6.0 --no-stub flash-id: Flash Manufacturer 0x68, Device 0x4018, размер 16 МБ, Quad SPI / 3.3 V.
- esptool v5.6.0 --no-stub get-security-info: Secure Boot Disabled; Flash Encryption Disabled; SPI_BOOT_CRYPT_CNT 0x0.
- Подключение к ROM загрузчику успешно. Запуск тестовой прошивки с двумя аппаратными сбросами подтверждён; проверка PSRAM, GPIO, физической кнопки BOOT, стабильности питания и power-cycle ещё НЕ проводилась.
- Отдельный S3-проект собран и прошит на лабораторный экземпляр ESP32-S3 (см. HIL ниже). Тест PSRAM, NVS Encryption, Flash Encryption, Secure Boot и OTA НЕ выполнен; защиты включать нельзя до отдельного согласования.
- До этапа T-101 компиляция не проводилась; в рамках T-101 сборка состоялась. Проверка PSRAM под нагрузкой, обращения к Dahua и Telegram не запускались. Диагностика esptool ранее выполнялась без записи Flash/eFuse; ROM-инструмент автоматически делал аппаратный сброс через RTS.

## Подготовка Git (2026-10-29)
- Создан .gitignore для дампов Flash, бинарников, результатов сборки, журналов, виртуальных окружений и типовых файлов секретов.
- Явно выбраны 16 исходных/документационных файлов для индекса Git. Резервный образ, журналы и сборки исключены; проверено git check-ignore для пяти характерных путей.
- В выбранных файлах выполнен ограниченный поиск характерных форматов токенов, приватных ключей и hardcoded password/token: 0 совпадений. Этот поиск НЕ гарантирует отсутствия секретов.
- Git настроен в ветке main, remote origin: https://github.com/idenisfomin/dahua-watch-esp32.git.
- Приватность удалённого репозитория подтверждена как Private через GitHub list_repositories, владелец idenisfomin.
- Выполнен git push --set-upstream origin main, проверено совпадение SHA первоначального коммита 983a39680aa0a32f37c42ea2f8334102bbf0793e через git ls-remote и git rev-parse.
- В первоначальном коммите 16 текстовых файлов; резервный образ Flash, бинарники и журналы не опубликованы.
- Произведена ограниченная проверка типовых форматов секретов в содержимом коммита (0 совпадений). Это не исключает скрытые конфиденциальные данные или иных уязвимостей. Дополнительный аудит необходим перед клиентским релизом.
- Коммит документационного подтверждения T-005 следует после первоначальной публикации.

## Лабораторная сборка ESP32-S3 (T-101, исторический протокол до T104-B, 2026-10-29)
- Стенд: macOS 13.7.8 x86_64; Python 3.11.17, CMake 4.4.3, Ninja 1.13.2, Xtensa GCC 14.2.0.
- Исходники Espressif: ESP-IDF tag v5.5.6, фактический SHA 880a203ae603d08a94d06aa01e0d6761958e5e9e, 23 submodules без отсутствующих при проверке.
- SDK установлен отдельно в ~/esp/esp-idf-v5.5.6, инструменты — ~/.espressif. Не включены в Git проекта.
- Файлы новой лабораторной прошивки: firmware/esp32s3/CMakeLists.txt, main/CMakeLists.txt, main/main.c, sdkconfig.defaults, README.md.
- Выполнены: активация ESP-IDF, `idf.py set-target esp32s3`, `idf.py build`, `idf.py size` — успешны.
- Проверка бинарника: `.venv311/bin/python -m esptool image-info firmware/esp32s3/build/dahua_guard_s3_lab.bin`; определён ESP32-S3, Flash 16 MB, mode DIO, 80 MHz, checksum и hash valid.
- Размер бинарника: 192288 байт (0x2ef20, 188 KiB); стандартный раздел приложения при лабораторной конфигурации — 0x100000 байт, запас около 82%. Это не production partition table с OTA.
- Информация idf.py size: DIRAM 56371 байт использовано из 341760 байт. Это статическая оценка, НЕ измерение свободной памяти работающей платы.
- PSRAM намеренно НЕ активирована в sdkconfig.defaults — запуск и тест памяти вынесены в T-104. Значение 0 для зарегистрированной PSRAM при будущей лабораторной загрузке не должно трактоваться как отсутствие микросхемы.
- При первой преждевременной попытке export.sh отсутствовали части Python-зависимостей; после завершения install.sh повторная проверка зависимостей, экспорт и сборка прошли.
- Перед записью образ не был установлен на S3; затем по отдельному разрешению выполнены резервное копирование и HIL-тесты, см. раздел ниже. eFuse, Dahua и Telegram не затрагивались.
- T-101 завершена по критериям минимального приложения, сборки и аппаратного запуска; production-функции не реализованы.

## Аппаратный запуск и безопасная прошивка ESP32-S3 (T-101 DONE, исторический протокол до T104-B, 2026-10-29)
- Получено отдельное разрешение владельца на резервную копию Flash и запись лабораторной прошивки; eFuse и security-режимы не менялись.
- Перед записью повторены независимые read-only проверки `chip-id`, `flash-id` и `get-security-info`; подтвердились ESP32-S3 rev v0.2, Flash 16 МБ, отсутствие Secure Boot/Flash Encryption.
- При чтении Flash на 460800 обнаружена ошибка последовательного обмена. Контрольные независимые чтения 64 КБ @115200 и 256 КБ @230400 совпали.
- Выполнено `esptool read-flash --no-progress 0 0x1000000` при 230400: файл 16 777 216 байт. Проверены SHA-256, сравнение первых 256 КБ с отдельным образцом и независимое чтение последних 64 КБ. Резервная копия и фактический SHA хранятся ТОЛЬКО локально в `~/esp/device-backups/`, права каталога 700 и файла 600, вне Git. Дамп не шифрован дополнительно и может содержать конфиденциальные данные.
- `idf.py -p /dev/cu.USB_SERIAL_REDACTED -b 115200 flash` — успех; прошиты bootloader 0x0, partition table 0x8000, app 0x10000. Полное стирание Flash не выполнялось. esptool v4.12 проверил хеш каждого из трёх компонентов.
- `esptool v5.6.0 verify-flash 0x10000 firmware/esp32s3/build/dahua_guard_s3_lab.bin` — verification successful (digest matched), 192 288 байт.
- HIL запуск после аппаратного сброса через RTS/USB-UART: ESP-IDF v5.5.6, 2 ядра, chip revision 2; internal 8-bit heap 405812 total / 388200 free bytes; PSRAM 0 total / 0 free. Ошибок panic в собранном логе не обнаружено. PSRAM=0 ожидаемо, поскольку CONFIG_SPIRAM намеренно не включён.
- После второго аппаратного сброса повторены проверки наличия баннера, версии SDK, двух ядер, показателей RAM, отсутствия panic — все успешно.
- Post-flash `get-security-info --no-stub`: Secure Boot Disabled, Flash Encryption Disabled, SPI_BOOT_CRYPT_CNT 0x0. eFuse не изменялись.
- Не проверены: PSRAM (физическая аллокация и data patterns), BOOT-кнопка, длительная стабильность, power loss, Wi-Fi, Dahua API, Telegram, OTA, NVS Encryption и аппаратные функции безопасности. Лабораторный образ нельзя выдавать за готовое устройство.
- Новая задача: T-104 настройка PSRAM, измерения памяти/стека и дизайн двухслотовой OTA partition table. T-004 (полный паспорт платы) остаётся IN_PROGRESS.

## Документация этапа T-104 (2026-10-29)
- Составлен документ `docs/T104_PSRAM_MEMORY_OTA_PLAN.md`: предусловия, конфигурация `esp_psram`, испытания PSRAM с паттернами, внутренний heap/стек, негативные сценарии и критерии приёмки.
- Проверены реальные Kconfig символы ESP-IDF v5.5.6 в `components/esp_psram/esp32s3/Kconfig.spiram` и `components/esp_psram/Kconfig.spiram.common`; отмечена необходимость подключения `esp_psram` в сборку.
- Пример CSV-плана на 16 МБ проверен только офлайн с `gen_esp32part.py --offset 0x8000 --flash-size 16MB`: nvs @0x9000, nvs_keys @0x19000, otadata @0x1A000, phy_init @0x1C000, ota_0 @0x20000 размер 4 МиБ, ota_1 @0x420000 размер 4 МиБ. Перекрытий/выхода за Flash нет; бинарная таблица 3072 байт.
- Это документация, а НЕ новая прошивка или новая разметка. `sdkconfig.defaults`, исходный `main.c`, Flash/eFuse и локальные резервные копии НЕ изменены.
- PSRAM на плате по-прежнему НЕ протестирована. T-104 остаётся IN_PROGRESS.

## Испытание T104-A/B на ESP32-S3 (2026-10-29; T104-B DONE)
- Ветка `codex/t104-a-psram`, commit `b0acdd721833b5c69592d92a3bc3aaf9ebda53f2`. Изменены только S3 `main.c`, `main/CMakeLists.txt` и `sdkconfig.defaults`: компонент `esp_psram`, Octal PSRAM, 40 МГц, автоопределение, boot init, встроенный memtest, `MALLOC_CAP_SPIRAM`; внешние стеки и игнорирование отсутствующей PSRAM не включены.
- Code review + независимая чистая сборка из файлов ветки (в отдельном каталоге вне репозитория) прошли до разрешения на запись. Повторно выполнены `idf.py reconfigure`, `idf.py build`, `idf.py size` в основной рабочей директории после разрешения. Фактический `app.bin`: **199088 байт, 0x309b0**, app version `b0acdd7`, ESP-IDF v5.5.6; single-app разметка не изменена.
- С отдельного разрешения владельца повторены ROM chip/Flash/security проверки: ESP32-S3 rev v0.2, Flash 16 МБ, исходно Secure Boot и Flash Encryption выключены.
- Сохранность старого полного дампа Flash 16 МиБ подтверждена повторным SHA-256. Снята дополнительная перед-T104-B резервная копия **0x40000 (262144 байт)** из текущей Flash, покрывающая все области записи лабораторной сборки (загрузчик, таблица разделов, приложение). Оба файла сохранены в `~/esp/device-backups/` вне Git с ограниченным доступом. Снимок 256 КиБ не является новым полным дампом Flash. Возможные секреты в дампах не публиковать.
- `idf.py -p <USB-UART> -b 115200 flash` — завершено, проверены хеши трёх записанных компонентов; без полного стирания. Дополнительно `esptool v5.6.0 verify-flash 0x10000 .../dahua_guard_s3_lab.bin` — `Verification successful (digest matched)`, 199088 байт.
- HIL boot #1 через USB-UART: `esp_psram: Found 8MB PSRAM device`; `Speed: 40MHz`; `SPI SRAM memory test OK`; `PSRAM initialized: yes`; `PSRAM available by API: 8388608 bytes`. Heap PSRAM: total 8388608, free/min 8386156, largest 8257536 байт. Internal 8-bit heap: total 402380, free/min 384880, largest 319488 байт.
- HIL boot #2 после отдельного RTS-reset: распознавание 8 МБ, скорость 40 МГц, встроенный memtest OK и завершение app_main подтверждены повторно; в двух захваченных UART-выводах panic не выявлен.
- Post-flash `get-security-info --no-stub` подтвердил: Secure Boot Disabled; Flash Encryption Disabled; SPI_BOOT_CRYPT_CNT 0x0. eFuse не изменяли.
- Локальные необработанные UART/Flash-журналы в `~/esp/device-backups/` (не отправлять в Git, могут содержать идентификаторы).
- **Предел доказательств:** встроенный memtest ESP-IDF не равен полному независимому тестированию всего физического объёма. Приложение ещё не выполняет отдельные patterntests, стресс-тесты/аллоцирование с отказами, нагрузку Wi-Fi/TLS, анализ стека, длительный прогон, cold-power-cycle. T104-C/D/E/F/G остаются незавершёнными; общая T-104 — IN_PROGRESS.
- Git-ветка локальная; merge в `main` и push этой ветки не выполнялись.

## T104-C — исторический протокол офлайн-подготовки (до HIL, 2026-10-29)

- Создана локальная ветка `lab/t104-c-psram-patterns` от `02ac23d`.
  В S3 добавлены `psram_patterns.c`, `psram_test.c`, заголовки,
  обновлены `main.c` и `main/CMakeLists.txt`. Код только тестирует volatile PSRAM;
  сеть, Flash, Dahua, Telegram, eFuse не затрагиваются.
- План: 4 КиБ / 32 КиБ / 256 КиБ / 1 МиБ, затем 7 × 1 МиБ
  одновременно, 6 шаблонов, 3 цикла; целевое логическое покрытие
  7 340 032 байт, это **НЕ результат физической проверки**.
- Выполнены native host-тесты: контрольные векторы генератора,
  успешный сценарий полного теста, искусственный OOM и изменение байта;
  правильное завершение и освобождение буферов проверены моками.
  Моки не проверяют PSRAM реальной платы.
- Финальные офлайн-проверки: `firmware/esp32s3/tests/host/run.sh` — PASS (положительный сценарий, OOM, повреждение данных, 9 эталонных векторов); `clang --analyze` — PASS; `idf.py reconfigure`, `idf.py build`, `idf.py size` на ESP-IDF v5.5.6 — PASS. Размер `build/dahua_guard_s3_lab.bin` = **201728 байт (0x31400)**, 81% текущего single-app раздела остаётся свободным; независимое финальное image-info/версия коммита проверяются перед HIL.
- На момент этой подготовки T104-C был IN_PROGRESS; результаты HIL и новый статус DONE указаны ниже. Общий T-104 по-прежнему IN_PROGRESS. Инструкция: `docs/T104C_PSRAM_TEST_PLAN.md`.

## T104-C — аппаратные испытания (2026-10-29, DONE)

- Отдельное согласие на запись тестовой ESP32-S3 получено. Приложение из коммита `1c8eed0` (ветка `lab/t104-c-psram-patterns`), ESP-IDF v5.5.6; образ 201728 байт, одиночный раздел app, Flash 16 МБ, Octal PSRAM @40 МГц.
- Перед записью подтверждены плата ESP32-S3 rev v0.2, параметры Flash/security, чистая рабочая ветка и контрольные суммы образа; SHA-256 ранее сохранённых полного 16-МБ дампа и предшествующего 256-КиБ снимка проверен. Дополнительно считан и хеширован **текущий** app `0x10000`/`0x40000` (256 КиБ); считывание таблицы `0x8000`/`0xC00` и побайтовое сравнение с файлом сборки подтвердили совпадение. Дампы/сырые логи только локально в `~/esp/device-backups/` с ограниченным доступом, не в Git.
- esptool v5.6.0 `write-flash` — записано **только приложение** `0x10000`. Загрузчик и разметка не перезаписывались, полного erase и операций с eFuse не было; `verify-flash 0x10000` PASS (digest matched). Postflash ROM подтвердил Secure Boot Disabled, Flash Encryption Disabled, SPI_BOOT_CRYPT_CNT 0x0.
- **Два независимых запуска после RTS-reset:** ESP-IDF `SPI SRAM memory test OK`, обнаружено 8388608 байт PSRAM, тест 4 КиБ, 32 КиБ, 256 КиБ, 1 МиБ и одновременная аллокация 7 × 1 МиБ (**7340032 байта**, 87,5% **логического** объёма). **18 PASS-паттернов и 3 цикла каждый**, `verified_bytes=140206080` сравнений за запуск, `mismatches=0`, `allocation_failures=0`, контролируемый OOM PASS, итог `T104C_RESULT PASS` в обоих выводах.
- Машинный разбор UART подтвердил **13/13 проверок PASS** для каждого запуска, panic/WDT в логах не обнаружены. PSRAM heap после освобождения совпал с исходным **8386156 байт**, минимум за тест **1046096 байт**, largest free block после освобождения **8257536 байт**; свободная внутренняя RAM **384880 байт**, stack HWM main task **1904 байта** (предварительно, не подтверждает T104-D).
- **Ограничения:** логическое покрытие 7 МиБ не является проверкой всех физических адресов 8 МиБ. Не выполнены cold-power-cycle, длительная/температурная/сетевая нагрузка, проверка питания, Dahua/Telegram и OTA. T104-C DONE только по заданным критериям, вся **T-104 остаётся IN_PROGRESS** до D/E/F/G. Протокол `docs/T104C_PSRAM_TEST_PLAN.md`; push/merge не выполнялись и исходники ESP32-C3 не менялись.

## T104-D1 — исторический протокол офлайн-подготовки (до аппаратного HIL, 2026-10-29)

- Создана локальная ветка `lab/t104-d-internal-heap` после T104-C, изменения только S3.
- Диагностический модуль `memory_profile.c` выполняется после T104-C PASS:
  24×2 КиБ внутренних блоков, освобождение чётных, повторная
  аллокация 12×1 КиБ, три цикла; контроль содержимого, integrity, свободного
  объёма, largest block и stack high-water mark основной задачи.
  Ограничение оставшейся внутренней RAM — 192 КиБ, watermark — ≥1024 байт.
- Выполненные host-тесты: успешный цикл, сбой malloc на исходных и
  дополнительных блоках, намеренная порча данных, низкий watermark,
  отказ heap-integrity; все ожидаемые исходы получены. T104-C regression
  host-тесты также прошли. Эмуляция не доказывает поведение ESP32.
- Дополнительно реально выполнены `clang --analyze` для `memory_profile.c` (0 diagnostics), `idf.py reconfigure`, `idf.py build`, `idf.py size` на ESP-IDF v5.5.6. Собранный без коммита образ содержит `204720 байт (0x31fb0)`; checksum/validation hash корректны. После коммита потребуется проверить идентификатор версии итогового бинарника.
- На момент подготовки T104-D не прошивалась; последующие аппаратные результаты и запись `e352dea` указаны ниже.
- На момент подготовки T104-D1 требовал HIL; ниже приведены фактические успешные результаты. D2 зависит от будущих сетевых задач Wi-Fi/TLS/Dahua. Общий T104-D остаётся IN_PROGRESS.
  Подробности: `docs/T104D_INTERNAL_HEAP_PLAN.md`.

## T-102 — аудит имеющейся C3 логики (2026-10-29, read-only)

- Подтверждены по исходникам C3 методы `global.login`,
  `userManager.getUserInfoAll`, `userManager.deleteUser` и проверка
  исчезновения учётной записи. В C3 `guard_armed` сохраняется в NVS
  между перезапусками.
- Это **только описание исходников**, Dahua API конкретной модели
  ещё не проверен. Существующий C3 не модифицирован.
  Подробности: `docs/T102_C3_READONLY_AUDIT.md`; T-102 остаётся BLOCKED.

## T104-D1 — аппаратные испытания (2026-10-29; D1 DONE)

- Отдельное разрешение пользователя на тестовую ESP32-S3 получено. Проверены ветка `lab/t104-d-internal-heap`, коммит исходников `e352dea`, фактический бинарник размером **204720 байт**, ESP-IDF v5.5.6, чип ESP32-S3 rev v0.2 и Flash 16 МБ. До записи проверена целостность прежних резервных копий SHA-256. Созданы и проверены SHA-256 новый снимок текущего T104-C приложения `0x10000` длиной `0x40000` и таблица разделов `0x8000` длиной `0xC00`. Считанная таблица разделов побайтно совпала с таблицей сборки; версия предыдущего приложения `1c8eed0` обнаружена.
- Выполнена **только запись приложения** esptool по адресу `0x10000`, 204720 байт. Данные подтверждены при записи и повторным независимым `verify-flash` (digest matched). Bootloader и partition table не записывались, полный erase и eFuse операции не выполнялись. Postflash `get-security-info`: Secure Boot Disabled, Flash Encryption Disabled, SPI_BOOT_CRYPT_CNT=0x0.
- HIL #1 — тест после RTS reset; HIL #2 — повтор после **нового RTS reset**. В обоих запускаются сначала T104-C с 18 успешными 7-МиБ проверками по 6 шаблонам/3 циклам (в каждом 140206080 сравнений, ноль ошибок), затем T104-D1. Встроенный PSRAM memtest ESP-IDF в обоих успешен.
- **T104-D1 в обоих запусках:** три раунда выделения 24 блоков по 2048 байт, освобождения чётных и размещения 12 новых блоков по 1024 байта. Проверены целостность живых блоков, heap-integrity и освобождение на каждом раунде. После всех раундов: `T104D_EXPECTED_OOM_PASS` и `T104D_RESULT PASS`. Машинный разбор UART: все **15/15** условий первого и **16/16** второго прогона PASS, ни одного `T104D_FAIL`; panic/WDT в захваченных журналах не обнаружены.
- Замеры одинаковы между HIL #1/#2: internal heap baseline и после теста **384880 байт**, исходный и конечный largest-free-block **319488 байт**, минимальный свободный internal heap **335632 байта**, high-water mark свободного стека `app_main` после нагрузки **1840 байт** (ESP-IDF возвращает байты). Во время фрагментации свободно **347920 байт**, largest **286720 байт**. Все значения превышают проектные нижние пороги 192 КиБ heap и 1024 байта стека.
- Сырые UART и JSON-отчёты сохранены **только локально вне Git** в `~/esp/device-backups/esp32s3-t104d1-uart-hil-run{1,2}-20261029.{log,json}`; дампы/служебные логи тоже вне Git. Их нельзя публиковать, так как возможны идентификаторы платы. Подробности в `docs/T104D_INTERNAL_HEAP_PLAN.md`.
- Ограничения: HIL D1 **без Wi-Fi, TLS, Dahua, Telegram**, без длительных/температурных/cold-power испытаний и без испытаний стеков будущих сетевых задач. **T104-D1 DONE по лабораторным критериям**, но T104-D в целом **IN_PROGRESS до D2**; T-104 также IN_PROGRESS.

## T201/T202 — основание read-only S3 (2026-10-29; частично, без сети)

- Локальная ветка `lab/t201-t202-readonly-foundation` от `51c849f`.
  Добавлен `dahua_snapshot.c`: bounded cJSON, строгая проверка полей
  `id/result/params.users`, лимиты 16 КиБ/64 аккаунта, недопустимые
  имена/дубликаты/неполные ответы отвергаются. `validated_complete=0`
  всегда, так как реальная модель Dahua и API-ответы ещё не подтверждены.
- `wifi_retry.c`: только bounded backoff-алгоритм, не Wi-Fi-драйвер,
  нет SSID/секретов, сетевой стек не активируется.
- Новые host-тесты c синтетическими фикстурами — PASS, также
  регрессия T104-C/D1 PASS, `clang --analyze` для parser — 0 замечаний,
  `idf.py reconfigure/build/size` на ESP-IDF v5.5.6 — PASS.
  Два новых объекта скомпилированы, но функции не вызываются из
  `app_main`. Размер образа 204720 байт, валидные checksum/hash.
  Реальный Dahua/Telegram/Wi-Fi не опрашивались. Предыдущая
  HIL-прошивка `e352dea` на плате **не заменялась**.
- T-201 частично реализован, T-202 остаётся BLOCKED по T-102/T-103.
  Подробности: `docs/T201_T202_READONLY_FOUNDATION.md`.

## Разделение лабораторной и целевой Dahua (2026-10-29)

- Пользователь определил **DHI-NVR2216-I** как модель планируемого
  клиентского NVR. **Уточнение владельца от 2026-10-29:** текущий лабораторный регистратор — **DHI-XVR5104C-S2**, находящийся в общей сети, доступ предполагается через локальный HTTP на нестандартном порту. Ранее показанный скриншот NVR2216-I не относится к фактической модели тестового стенда. Модели различаются, и RPC/TLS-совместимость между ними не подтверждена.
- Официальный паспорт Dahua перечисляет для целевого NVR HTTP/HTTPS,
  CGI/SDK, а глобальный сайт относит NVR2216-I к Discontinued/EOL.
  Это не доказательство, что RPC2 `global.login`/`userManager.getUserInfoAll`
  поддерживаются на конкретном firmware, либо что для него доступны
  или недоступны security patches. Отдельная проверка обязательна.
- Ни тестовый XVR5104C-S2, ни целевая NVR2216-I программно не опрашивались; модель тестового регистратора сообщена владельцем. URL и сетевые реквизиты в Git не добавлялись. Код и прошивки S3/C3, настройки,
  аккаунты и секреты не изменялись.
- T-102 и сетевой T-202 всё ещё BLOCKED до подтверждения реальных
  read-only API-ответов и безопасного договора доступа.
  Матрица: `docs/DAHUA_COMPATIBILITY_MATRIX.md`.

## T-202 — challenge-response Dahua, сообщение владельца (2026-10-29)

- Со слов владельца, `global.login` на `/RPC2_Login` сначала даёт
  `realm/random/session`; H1/H2 MD5 UPPERCASE в режиме Default;
  затем вход и read-only `getUserInfoAll` / `getActiveUserInfoAll`
  через `/RPC2`, завершение `global.logout`. Формула совпадает
  с имеющимся C3-кодом. Нет независимых raw/очищенных ответов
  регистратора или доказательства выполнения из ESP32-S3.
- Добавлен **только изолированный** MD5 helper для ESP-IDF/Mbed TLS
  с ограничением длины/очисткой временной RAM. Host-тесты
  используют вымышленный набор данных: независимый эталонный
  MD5-вектор, отказы на ошибочных полях — PASS. Статический
  анализ Clang — 0 замечаний. ESP-IDF v5.5.6 reconfigure/build/size
  — PASS; объект helper скомпилирован, символ `mbedtls_md5`
  действительно экспортируется из `libmbedcrypto.a`.
  Размер диагностической прошивки 204720 байт; helper не вызывается
  из `app_main`, поэтому не является аппаратной проверкой логина.
  Сетевой клиент S3 ещё не реализован, клиентские секреты отсутствуют.
  Регрессии parser/Wi-Fi retry/T104-C/T104-D1 — PASS.
- HTTP в общей сети позволяет перехват challenge/H2 и MITM;
  не начинать реальную авторизацию без принятой сетевой защиты
  и минимальных прав. Документ: `docs/T202_RPC2_LOGIN_CONTRACT.md`.

## T-202 — read-only RPC2/HTTPS, офлайн-подэтап (2026-10-29)

- Ветка `lab/t202-rpc2-readonly-offline`: `dahua_rpc2_client.c`
  с ограниченным allowlist global.login/getUserInfoAll/logout,
  проверкой challenge, session, RPC ID, JSON,
  очисткой чувствительных буферов и fail-closed.
  `validated_complete=0` всегда, baseline не меняется.
- `dahua_rpc2_https.c`: только HTTPS, обязательный CA и
  hostname validation; нет HTTP fallback, нет автоматических
  redirect/retry, лимит ответа 16 КиБ и ограниченный блокирующий
  обмен. Не подключён к `app_main`, реальных запросов нет.
- Host-тесты RPC2 (19 сценариев), HTTPS и регрессии
  MD5/snapshot/Wi-Fi/T104-C/D1 — PASS; RPC2 с ASan/UBSan — PASS.
  Clang Analyzer обоих модулей — 0 замечаний;
  ESP-IDF v5.5.6 reconfigure/build/size — PASS,
  объекты скомпилированы. Образ 204720 байт, новые
  модули не вызываются из app_main. Реальные Wi-Fi STA,
  Dahua RPC, Telegram, provisioning и TLS HIL НЕ выполнялись.
  [Протокол и ограничения](docs/T202_READONLY_RPC2_OFFLINE.md).
- Тестовая ESP32-S3 сохраняет прошивку T104-D1 `e352dea`.
  Доступа к устройствам Dahua, флэш-операций и auto-delete не было.

## Первый live-network preflight XVR (2026-10-29)

- Проведены только неавторизованные TCP и HTTP HEAD запросы
  к лабораторному DHI-XVR5104C-S2 с Mac по просьбе владельца.
  Его HTTP-порт доступен, HEAD / = 200 OK, text/html.
  HEAD /RPC2 и HEAD /RPC2_Login завершились
  RemoteDisconnected — это не тест POST RPC2.
- TCP на 443 отклонён (ConnectionRefusedError); нельзя
  заключать, что HTTPS отсутствует на других портах.
  Никакого логина, пароля, MD5, POST, изменения сессий,
  пользователей или прошивки ESP32 не было.
- IP и идентификаторы в Git не включены. Полный протокол
  в docs/T202_READONLY_RPC2_OFFLINE.md.
  T-202 для live-аутентификации остаётся BLOCKED.

## Tailscale XVR routing blocker (2026-10-30)

- Mac дома, Android возле Dahua; Tailscale включён,
  телефон доступен через DERP. Подсеть Mac и сеть NVR
  пересекаются, маршрут к NVR направляется по en0,
  subnet route на Android не объявлен. TCP к DVR:
  TimeoutError. Приём Tailscale subnet routes на Mac включён.
- Следующее действие: точечный Android route /32 к NVR,
  одобрить в Tailscale Machines и проверить VPN route.
  Ни одного авторизованного Dahua запроса не было.
  Подробности: docs/T202_READONLY_RPC2_OFFLINE.md.

## Повторный тест Android Tailscale и публичного адреса (2026-10-30)

- Tailscale Running, Android peer Online, однако маршрут Dahua
  отсутствует в AllowedIPs, Mac посылает пакеты через en0,
  TCP до регистратора timeout.
- Публичный HTTPS адрес, сообщённый владельцем: TCP 443 timeout.
  TLS handshake не состоялся, принадлежность IP устройству
  не проверена, никаких сетевых учетных данных не отправлялось.
- Проверить Android route /32 и Admin Machines/Edit subnet routes,
  а также доступ телефона к LAN. Отчёт:
  docs/T202_READONLY_RPC2_OFFLINE.md.

## T-201 — offline Wi-Fi STA state machine (2026-10-30)

- Ветка `lab/t201-wifi-offline-state`, добавлен чистый C11
  автомат `wifi_link_state.c/h` с состояниями DISABLED,
  WAITING, CONNECTING, ONLINE. Использует предыдущую
  проверенную политику backoff 1/2/4/8/300 секунд.
- Не запускает сетевой стек до получения IPv4,
  выдаёт команды закрытия сессий при потере Wi-Fi/IP,
  сбрасывает счётчик после восстановления,
  корректно обрабатывает дубликаты событий, DHCP
  timeout 30 секунд, stop, переполнение таймеров.
- Фактически: host+ASan/UBSan PASS, 20000
  воспроизводимых событий, Clang Analyzer 0 diagnostics,
  регрессия T104-C/D1/Dahua RPC2/HTTPS PASS,
  ESP-IDF v5.5.6 reconfigure/build/size PASS,
  размер диагностического образа 204720 байт.
  Нет SSID/паролей, provisioning, доступа к сети,
  Tailscale/Dahua, записи Flash или работы с ESP32.
  `app_main` не менялся; ESP-IDF STA driver/event
  queue ещё не реализован.
- [Требования, тесты и ограничения](docs/T201_WIFI_OFFLINE_STATE.md).

## T-201-B — ESP-IDF STA adapter, без активации (2026-10-30)

- В отдельной лабораторной ветке добавлен wifi_sta_service:
  RAM-only config через WIFI_STORAGE_RAM, одновладелец
  FreeRTOS pump, ограниченная event queue 16 элементов,
  обработка IP/потери связи через прежний wifi_link_state.
  Переполнение событий переводит Wi-Fi в fail-stop до reboot.
  WPA2 Personal минимум и PMF optional/required по параметру.
  Фактически host/mock + ASan/UBSan PASS, регрессия Wi-Fi
  state/MD5/Dahua RPC2/HTTPS/T104-C/D1 PASS, Clang Analyzer
  0 diagnostics, ESP-IDF v5.5.6 reconfigure/build/size PASS.
  Образ 204720 байт, около 80% раздела single-app свободно.
- Интеграция из app_main по-прежнему отсутствует.
  Секреты не сохранялись и не поступали в проект;
  реальных Wi-Fi/Dahua/Tailscale запросов и Flash операций нет.
- Открыто: default netif helper ESP-IDF может assert при
  внутреннем отказе; реальные race/DHCP/stack/heap/HIL,
  Wi-Fi STA timing, SNTP/DNS и secure provisioning не проверены.
  [Контракт](docs/T201B_STA_DRIVER_OFFLINE.md),
  [проектирование provisioning](docs/T301_SECURE_PROVISIONING_GATE.md).

## T-201-B: офлайн-исправление инициализации STA (2026-10-30)

- От `e648817` создана ветка `lab/t201b-sta-init-recovery`. Убран
  `esp_netif_create_default_wifi_sta`; явные new/attach/default handlers
  проверяются по результату. Исправлена потеря handles при cleanup failure;
  ошибка cleanup сохраняется отдельно, остаток ресурсов помещается в карантин.
- Host fault injection + ASan/UBSan PASS, regression всех 8 прежних host
  runners PASS, Clang static analyzer без диагностик. IDF v5.5.6
  (`880a203ae603d08a94d06aa01e0d6761958e5e9e`) reconfigure/build/size PASS,
  образ 204720 байт. `git diff --check` PASS.
- SDK чистый и не изменён. Полностью неаварийный SDK путь не доказан:
  start_api сохраняет ESP_ERROR_CHECK; list insertion/rollback/IPC и
  unregister/RX cleanup имеют скрытые ошибки. Карантин — удержание памяти,
  не гарантия освобождения ресурсов. [Подробный отчёт](docs/T201B_STA_INIT_RECOVERY.md).
- app_main/C3 не менялись; Wi-Fi не активировался, HIL/Flash/eFuse/реальные
  credentials/Dahua/push/merge не выполнялись. Общая T-201 остаётся IN_PROGRESS.

## T-201-C — STA lifecycle fault injection / ABA (2026-10-30)

- Ветка lab/t201c-sta-lifecycle-offline: расширены host mocks
  и fault-injection runner. Production STA, app_main и SDK не менялись.
- Шесть сценариев на host проверяют start/stop partial failure,
  DHCP already stopped/IF_NOT_READY, события при stop,
  поздний IP с другим netif. ASan/UBSan PASS.
  Дополнительно регрессии Wi-Fi state/retry,
  Dahua RPC2/HTTPS/MD5/snapshot, T104-C/D1 PASS,
  Clang analyzer 0 замечаний,
  ESP-IDF v5.5.6 reconfigure/build/size выполнены:
  диагностический образ 204720 байт; app_main прежний.
- **Открытый блокер:** stale GOT_IP со старым, но повторно
  выделенным адресом netif в mock ошибочно переводит
  новую попытку Wi-Fi в ONLINE. Это не аппаратно
  подтверждённый инцидент, но проверка корреляции
  недостаточна. T-201 не готов к production activation.
  Документ: docs/T201C_STA_LIFECYCLE_FAULTS.md.

## Основные риски
1. Текущие исходники C3 не соответствуют производственному профилю безопасности.
2. Нет подтверждённого API-контракта конкретного Dahua и доказательств отсутствия пропусков событий.
3. HTTP Dahua уязвим к MITM в недоверенной сети.
4. Автоматическое удаление может лишить владельца доступа; на S3 оно не должно включаться до отдельной проверки/разрешения.
5. Дамп Flash C3, логи и локальные конфигурации нельзя случайно добавить в Git.
6. Security/eFuse возможности нельзя считать включёнными только по поддержке со стороны ESP32-S3.

## Следующие действия
1. T-104: безопасно включить и аппаратно проверить PSRAM, измерить доступную внутреннюю память и стек, разработать разделы с OTA_0/OTA_1.
2. T-004: проверить pinout/GPIO и физическую BOOT на новой плате; T-102: обследовать API Dahua на тестовом регистраторе.
3. Затем спроектировать и протестировать read-only MVP, сохраняя C3 как reference.

## Формат будущего отчёта о проверке
Дата / версия платы и SDK / команда / стенд / ожидаемый результат / фактический результат / логи без секретов / вывод / остаточный риск.


## T-201-D — корреляция событий и fail-closed ограничение (2026-10-30)

- От чистого `2c1c855331671f8643954f06df235a767c094e3b` создана
  `lab/t201d-sta-event-correlation`. SDK v5.5.6/880a203 проверен локально.
- Исходники подтверждают: unregister ждёт in-flight callback из owner task,
  но не очищает FIFO; payload не содержит поколения. Доставка queued event
  новой регистрации возможна по dispatcher; достижимость ложного ONLINE
  после реального stop/start не доказана (нужно учитывать FIFO и STA_START).
- Выбран вариант C: один опубликованный STA lifecycle и один connect за boot;
  stop делает FAULTED sticky даже при успешном cleanup. Вторая попытка connect
  блокируется до вызова драйвера. Счётчик поколения не имитируется.
- Сохранены RAM-only/nvs_enable=0, bounded queue, owner pump, WPA2/PMF,
  DHCP timeout и код backoff. **Автоматический reconnect теперь запрещён**;
  FR-01 не выполнено, это временное containment, не готовое восстановление.
- ASan/UBSan: T201-C/D 9 сценариев и STA 25 изолированных сценариев PASS;
  Wi-Fi state machine (20 000 событий), retry, snapshot, MD5, RPC2/HTTPS,
  T104-C/D1 регрессии PASS. Clang Analyzer STA: 0 диагностик.
- `idf.py reconfigure build size`: PASS; объект STA пересобран, bin 204720 bytes,
  size image 204601 bytes, DIRAM 59843 bytes, 80% app partition свободно.
  Первый reconfigure заблокирован sandbox sysctl/psutil; разрешённый повтор
  вне sandbox успешен. Прошивка/плата не запускались.
- Выполнен отдельный code/security проход тем же Codex; это не внешний аудит.
  Не сняты блокеры ownership/HIL/SDK quiescence/FR-01.
- app_main/C3/SDK/Flash/NVS/eFuse не изменены; настоящие credentials,
  Wi-Fi/Dahua, push и merge не использовались. T-201-D BLOCKED для безопасного
  restart и production; офлайн containment завершён, общая T-201 IN_PROGRESS.
- [Полный отчёт, таблица переходов, SDK references, тесты и HIL](docs/T201D_STA_EVENT_CORRELATION.md).


## T-201-E — частичная приёмка, reconnect BLOCKED (2026-10-30)

Исследован reconnect без пересоздания netif: esp_netif_down_api останавливает
DHCP и сбрасывает IPv4, но полного доказательства прекращения старых producers
до барьера нет. Выбран вариант D: сохранить T201-D; production source не менялся.
Добавлен негативный host-тест ошибки disconnect на DHCP deadline.
Все host runners (T201-C/D/E, STA, state machine 20000 событий, retry,
snapshot, MD5, RPC2 с ASan/UBSan, HTTPS, T104-C/D1) завершились успешно.
T201-C/D/E и STA проверены ASan/UBSan. Clang Analyzer: 0 диагностик.
idf.py reconfigure/build/size: exit 0, bin 204720 bytes, DIRAM 59843 bytes,
80% app partition свободно. Логи /tmp/t201e-host.log, /tmp/t201e-build.log;
новый disconnect-error тест дополнительно выполнен в T201-C runner.

FR-01, immediate transport gate, post OOM и безопасный reconnect остаются
блокерами. Восстановление после возвращения AP не проверено и не реализовано.
Матрица 36 критериев отделяет host evidence от невыполненных HIL сценариев.
Следующий этап — изолированный prototype A+B с доказательством quiescence;
SDK patch только в отдельной копии, если public API окажутся недостаточными.
[Исследование и HIL-план](docs/T201E_STA_SAFE_RECONNECT.md),
[самопроверка code/security](docs/T201E_STA_SAFE_RECONNECT_REVIEW.md).
T-201 остаётся IN_PROGRESS. Плата, Wi-Fi, Dahua, app_main, C3, SDK,
Flash/NVS/eFuse не затрагивались; push/merge не выполнялись.


## T-201-F — исследовательский прототип, IN_PROGRESS (2026-10-31)

Marker-only отвергнут: delayed old GOT после ACK/new connect даёт false ONLINE.
Изолированная tagged/quiescent модель выполнила 3000 reconnect и >30000 событий;
это условная liveness модели, не public SDK guarantee. Production guards сохранены.
ASan/UBSan/Clang и все запущенные регрессии PASS; IDF reconfigure/build/size exit 0,
bin 204720 bytes. HIL не выполнялся. Настоящая concurrent admission транспорта,
SDK lifetime и часть отдельных fault сценариев остаются BLOCKED.
Не отмечать T-201 завершённой. Следующий этап — закрытие этих пробелов модели,
затем отдельно разрешённый diagnostic HIL. SDK/app_main/C3 не изменены.
[Отчёт](docs/T201F_STA_EVENT_BARRIER_PROTOTYPE.md),
[самопроверка](docs/T201F_STA_EVENT_BARRIER_REVIEW.md).


## T201-G — самостоятельный diagnostic target (2026-10-31)

От 4cb1878 создан lab/t201g-s3-wifi-diagnostic. Новый firmware/esp32s3-diagnostic
компилируется ESP-IDF v5.5.6 под S3. При boot радио не запускается;
ARM TEST/JOIN/CONNECT требуют явных команд оператора. Только synthetic test AP.
Gate firmware постоянно закрыт; source time/producer UNKNOWN, IP snapshot не
означает корреляцию. WIFI_STORAGE_RAM/nvs_enable=0, PHY NVS persistence off.
Observer 120000 событий, host mutex gate 10000 concurrency итераций:
ASan/UBSan, отдельный ThreadSanitizer и Clang Analyzer PASS.
T201-C/D/E/F и все production host regressions PASS. Финальный bin 756896 bytes,
DIRAM 110779; IDF reconfigure/build/size PASS. Single-app factory 1MiB, free 28%.
Production граф/ELF не включают diagnostic code. SDK, app_main/C3 не изменены.
Полный новый controller host harness и HIL открыты; T201-G IN_PROGRESS,
аппаратная приёмка BLOCKED. Прошивки/USB/сети/Flash/eFuse/push/merge не было.
[Отчёт](docs/T201G_S3_WIFI_DIAGNOSTIC.md), [review](docs/T201G_S3_WIFI_DIAGNOSTIC_REVIEW.md),
[HIL-план](docs/T201G_HIL_EXECUTION_PLAN.md).


## T201-G1 — офлайн проверка реального diagnostic controller (2026-10-31)

От чистого 12f9e272bbe1c70f782636eb78274ff2cc8af99f создана ветка
lab/t201g1-controller-fault-injection. Выделен общий controller.c/.h;
production STA/main/C3/SDK не менялись. Host включает тот же controller TU.
34 изолированных сценария ASan/UBSan и отдельно TSan PASS; Clang Analyzer
controller/observer/gate без диагностик. Исправлены dropped CAS saturation,
UART partial/overlong framing, повторный CONNECT, нулевые таймеры, late ACK,
late IP после stop/disconnect, command overflow и assertion-helper create.
Очереди/callback targets и partial resources удерживаются до reboot, gate CLOSED.
Все production host regressions (T201-C/D/E/F, STA/state/retry, snapshot,
auth/RPC2/HTTPS, T104-C/D1) exit 0. Диагностические observer/gate также PASS.
IDF v5.5.6 reconfigure/build/size exit 0; финальный bin 738992 bytes (0xb46b0),
size image738877, DIRAM111299, factory1MiB free30%. Map: event queue1024,
command queue448, error buffer384 bytes; input/owner stacks4096/3584 configured.
PSRAM off, PHY calibration persistence off; actual heap/stack/WDT HIL UNKNOWN.
Production compile graph/ELF не включают diagnostic code, SDK git status чист.
Никаких USB/flash/Wi-Fi/Dahua/real credentials/eFuse/push/merge действий.
Offline acceptance ограничена public API/retention policy; скрытые SDK ошибки
и аппаратные свойства не доказаны. HIL BLOCKED до отдельного разрешения.
[Отчёт](docs/T201G1_CONTROLLER_FAULT_INJECTION.md),
[самопроверка](docs/T201G1_CONTROLLER_SECURITY_REVIEW.md).

## T201-G1.1 — DONE (офлайн коррекция), HIL BLOCKED (2026-10-31)

От чистого 4655ef789a0a712422a0fa64241d461999ea1aae создана ветка
lab/t201g11-late-wifi-event-guards. S50 до fix воспроизвёл started=0/link=1,
assert exit134; после fix PASS с link=0. Phase filter перед observer сохраняет
исходное событие в журнале (phase_allowed); STOP/DISCONNECT сразу очищают flags.
15 новых +34 прежних controller scenarios, observer120000, gate10000:
ASan/UBSan, отдельный TSan, Clang Analyzer PASS. Production host regressions
T201-C/D/E/F, STA/state/retry, snapshot/auth/RPC2/HTTPS/T104-C/D1 PASS.
Оба IDF reconfigure/build/size PASS: diagnostic bin739152 (+160), image739041,
DIRAM111299; production bin204720 (без изменения), image204601, DIRAM59843.
Production compile_commands (976 units)/build.ninja/ELF без diagnostic code;
production/C3 diff пуст, SDK чист. Transport CLOSED, source UNKNOWN;
поздний GOT после нового CONNECT не коррелируется этим фильтром.
USB/прошивка/сети/Dahua/Flash/eFuse не затрагивались. T-201 не завершена.
[Отчёт и команды](docs/T201G11_LATE_WIFI_EVENTS.md),
[самопроверка](docs/T201G11_SECURITY_REVIEW.md).

## FR-01 — PARTIAL: proof/oracle и изолированная policy (2026-11-02)

Исходный чистый f2a260c269ec8188c6d743013bdcfe44cbc71e2b; ветка
lab/fr01-recovery-proof. Architecture/oracle отдельным коммитом до кода.
Новый тест настоящего G1.1 controller воспроизводит old GOT после ACK/CONNECT2:
snapshot validated=1, source UNKNOWN, gate CLOSED. Это ограничение корреляции,
не доказанная аппаратная последовательность и не false ONLINE текущей диагностики.

Сравнены один lifecycle, полная reinit и controlled reboot. Production алгоритм
не выбран без proof; для альтернативы C реализован изолированный owner-only
coordinator бюджета6, persist-before-connect, jitter/backoff и deadlines.
Он выдаёт intents, не выполняет reboot/Wi-Fi/storage и не имеет validated/gate-open
пути. Ledger/credentials/reset/transport adapters отсутствуют; FR-01 не завершена.

Новые ASan/UBSan/Clang PASS:9 групп,6 interleavings,20000 simulated policy boots;
actual-controller counterexample PASS. Прежние49 controller tests, observer120000,
gate10000 и их TSan/Clang PASS; production C/D/E/F, STA/state/retry,
snapshot/auth/RPC2/HTTPS/T104-C/D1 runners exit0. Три IDF reconfigure/build/size PASS:
policy compile target bin192496/DIRAM56371, diagnostic739152/111299,
прежний S3 bin204720/59843. Graph/ELF проверка подтверждает изоляцию.
Production/diagnostic/C3 исходники и SDK не менялись. HIL recovery NOT RUN;
рабочая S3/USB/сети/Dahua/Flash/NVS/eFuse не затрагивались, push/merge нет.
[Architecture](docs/FR01_RECOVERY_ARCHITECTURE.md),
[матрица и команды](docs/FR01_RECOVERY_VERIFICATION.md),
[review](docs/FR01_RECOVERY_SECURITY_REVIEW.md), [HIL](docs/FR01_RECOVERY_HIL_PLAN.md).

## FR-01/P2 — library contracts PASS, FR-01 PARTIAL (2026-11-02)

От чистого6489edf468f3b435eca2fb138509cf3019c2a3d5 создана
lab/fr01-p2-recovery-contracts. Старый runner работает без rg (POSIX grep,
ошибки scan fail closed). Изолированы 32-byte ledger/slow retry и owner drain
с8 slots, без SDK/storage/reset/network executor. Один permit после30–35min
непрерывного uptime каждого настоящего boot; failures6 больше не permanent
budget stop. Maintenance storage/cleanup faults остаются запретами.

P2 ASan/UBSan/TSan/Clang PASS:33 torn prefixes,32 corruption positions,
10000 simulated boots; drain10000 повторений3 порядков и pthread2x10000.
Отдельный reviewer выявил pre-init BLOCKED reset: regression RED→fix→PASS;
его сохранённый harness проверяет597870 prefixes. Это не внешний аудит.
Прежние FR01/controller/production runners PASS. Три IDF reconfigure/build/size
PASS: experimental bin193360/image193245/DIRAM56371, production204720/204601/59843,
diagnostic739152/739041/111299. Graph+ELF isolation PASS; SDK/source production,
diagnostic,C3 без изменений. HIL/USB/device/network actions NOT RUN.

NVS commit этой версии no-op; set_blob может сохранить до ошибки; CRC/NVS
не anti-rollback. esp_restart shutdown handlers не имеют доказанного общего
WCET. Credentials/backend/retirement/executor/source validation BLOCKED.
PRD требует восстановления без reboot; запасная reboot policy FR-01 не закрывает.
[Архитектура](docs/FR01_P2_CONTRACTS.md),
[проверки и команды](docs/FR01_P2_VERIFICATION.md),
[SDK](docs/FR01_P2_SDK_STORAGE_RESTART.md),
[review](docs/FR01_P2_INDEPENDENT_REVIEW.md).

## FR-01/P3 — independent freshness hypothesis (2026-11-02)

Base: 1ae98c1, new branch lab/fr01-p3-fresh-attestation. Pre-code
oracle and SDK analysis recorded in docs/FR01_P3_ARCHITECTURE.md.
Isolated host owner model uses Wi-Fi/IP events only as wakeup hints;
fresh per-attempt probe ticket and authenticated-challenge flags
represent NOT IMPLEMENTED network adapter obligations. Any loss
revokes, stale completions cannot revive model proof, no SDK
transport calls or real gate opening. Model silent loss without
delivered event can leave an unexpired lease true: NOT safe as
continuous proof of physical network. Test-only state != ONLINE.

ASan/UBSan and Clang Analyzer PASS; 300000 randomized model
transitions and P2 drain composition PASS. ESP-IDF experiment
compile-only .bin 193888 bytes PASS, ELF/compile graph isolation
PASS for existing S3, diagnostic and experimental projects.
Production/diagnostic/C3 code unchanged; HIL not performed.
FR-01 remains BLOCKED / PARTIAL until real no-reboot SDK path,
authenticator, cancellation, concurrency and independent HIL
are proven. See docs/FR01_P3_VERIFICATION.md.

## FR-01/P4 — isolated owner coordinator PASS / FR-01 PARTIAL (2026-11-03)

В ветке lab/fr01-p4-coordinator-offline до кода записаны
FR01_P4_DESIGN.md и p4/tests/ORACLE.md. Host-only P4 coordinator
синхронизирует P3 proof lease и P2 drain до любых model admission:
после expiry/revoke новые операции запрещены, а уже запущенные
tickets учитываются до подтверждённого completion либо BLOCKED.
Host retry после DRAINED моделируется без reboot, без вызовов
esp_wifi_connect / TLS / RPC / NVS.

P4 ASan/UBSan+Clang Analyzer PASS, 300000 модельных переходов;
независимо 177155 коротких interleavings и 4000 mutex-protected
pthread operations с TSan PASS. Mutation-тест показал RED без
expiry revoke; P1/P2/P3 и STA/Wi-Fi host регрессии PASS.
Экспериментальный ESP-IDF build и ELF/graph isolation PASS:
experimental bin194816, production204720, diagnostic739152.
Ни один из production/diagnostic/C3 исходников не изменён.

Полное восстановление Wi-Fi на устройстве и целостность реальных
TCP/TLS/RPC НЕ проверены. proof_ok и challenge_ok остаются внешними
модельными флагами, а отсутствие loss callback не гарантирует
закрытый сетевой допуск. P4 не подключается к рабочему transport.
FR-01 остаётся PARTIAL/BLOCKED. Подробности:
docs/FR01_P4_VERIFICATION.md.

## FR-01/P5 — OFFLINE network-owner intents и FreeRTOS queue (2026-11-03)

Основа deaea5d. В отдельной ветке lab/fr01-p5-offline-rtos-owner
созданы независимые ТЗ и oracle до реализации (3554fa5).
Экспериментальные p5_owner и p5_rtos: 16-entry static FreeRTOS
queue, non-blocking event hints, sticky overflow, Connect ACK
deadline 2s, модельные CONNECT/CANCEL intents, capped 1–60s retry,
P4 model gate/drain. Нет реального Wi-Fi/TLS/RPC/HTTP и закрытия
сокетов. FreeRTOS owner task не создаётся.

ASan/UBSan/Clang, TSan host queue (2 producers + owner), 30000
model recovery cycles, 20000 queue posts, mutation RED, P1-P4
и STA host regressions PASS. ESP-IDF v5.5.6 experimental build
PASS: .bin196928, image196813. ELF/compile-graph isolation:
production .bin204720, diagnostic739152 unchanged.
Firmware/C3, устройства, USB, Flash, NVS/eFuse и сети не затрагивались.

Production FR-01 = PARTIAL/BLOCKED: callback-to-owner bounded
latency, true connection proof, actual socket cancel, real SDK
reconnect/HIL всё ещё НЕ доказаны. См. docs/FR01_P5_VERIFICATION.md.

## FR-01/P6 — OFFLINE periodic task and resource lifecycle (2026-11-03)

Отдельная ветка lab/fr01-p6-periodic-owner-lifecycle от 74f2f03.
Перед кодом документированы ТЗ и независимый oracle (5a26b3b).
Host-only P6 runtime ограничивает интервал между owner observation
250мс, 251мс приводит к sticky fault, 8 resource slots
связывают P5 tickets с *mock* retire, отмена не равна завершению.
FreeRTOS task на базе xTaskCreateStatic/xTaskDelayUntil компилируется
с реальным ESP-IDF v5.5.6, но никогда не стартовала в этом проходе.
Статический стек 4096 байт, период 100мс — не подтверждён WCET.

P6 host ASan/UBSan, independent 4500 variants/13500 checks,
host task-create error cases, mutation RED, прежние P1-P5/Wi-Fi
регрессии — PASS. ESP-IDF experimental .bin 198256 байт,
build/isolation PASS; production .bin204720, diagnostic739152
артефакты не менялись. Real I/O/TLS/ESP32/HIL NOT RUN.
FR-01 остаётся PARTIAL. docs/FR01_P6_VERIFICATION.md.

## FR-01/P6 — повторная офлайн-проверка и USB preflight (2026-11-03)

Повторно PASS: P6 ASan/UBSan/Clang и task-create mock, 4500 variants/
13500 checks; FR01 P1–P5 host regressions; ESP-IDF v5.5.6
reconfigure/build/size (experimental bin 198256 bytes); compile graph/ELF
isolation. USB Serial обнаружен исключительно пассивно; UART не открывался,
Flash/reboot/Wi-Fi/Dahua не затрагивались. Production и diagnostic исходники
не менялись, их текущий runtime не проверен. P6 HIL NOT RUN,
FR-01 остаётся PARTIAL/BLOCKED. Подробнее:
[FR-01/P6 recheck](docs/FR01_P6_RECHECK_2026-11-03.md).

## FR-01/P6 — UART read-only preflight на рабочей ESP32-S3 (2026-11-03)

По явному разрешению владельца открыт порт USB-UART в режиме только чтения,
115200 baud, DTR/RTS выставлены false до открытия; получено 4609 байт / 88 строк.
UART сообщает project dahua_guard_s3_lab / app e352dea, совпадает с историческим
T201H rollback. Поток содержит ROM/boot/reset сигнатуры: **возможен сброс при
открытии UART, причинность НЕ доказана**. Повторно порт не открывали.
Raw production logs/credentials не сохранены и не опубликованы; Flash,
настройки, Wi-Fi, Dahua/Telegram не затрагивались. P6 runtime/scheduling/
Wi-Fi recovery NOT RUN; factory app не содержит запущенный experimental P6.
Порт закрыт. [Подробности](docs/FR01_P6_UART_PREFLIGHT_2026-11-03.md).

## FR-01/P6 — реальная статическая FreeRTOS-задача, HIL PASS / factory restore PASS (2026-11-03)

На отдельной ветке `lab/fr01-p6-hil-metrics` записаны предварительные ТЗ/oracle,
создан isolated HIL ESP-IDF v5.5.6 target, production/diagnostic/C3 не изменены.
Host P6 ASan/UBSan/Clang, 4500/13500 independent checks, P1–P5 regressions
PASS; HIL .bin 197136 bytes, обычный compile-only FR01 .bin 198608 bytes,
ELF/isolation PASS. На физической ESP32-S3 rev v0.2 предварительно подтверждены
security state (Secure Boot/Flash Encryption disabled), live original factory
1MiB и partition table 4KiB против защищённых локальных backup.

App-only HIL `write-flash 0x10000` и verify PASS. Реальная FreeRTOS задача:
12 serial samples, 121 wakeups к последнему sample, max gap 100ms,
min free task stack HWM 3332 bytes (из 4096), 0 fault samples, HIL COMPLETE.
После измерений обязательный rollback: original 1MiB factory write+verify PASS,
partition table verify PASS, UART подтверждает `dahua_guard_s3_lab` app version
`e352dea`; panic/WDT/brownout сигнатуры в коротком capture отсутствовали.
Из-за esptool были аппаратные reset; UART reopen также может вызвать reset.

**P6 idle scheduler HIL PASS / factory restoration PASS**, но фактический
мониторинг Dahua/Telegram после отката и no-reboot Wi-Fi recovery NOT TESTED.
Heap telemetry численно не сохранена; steady-state heap trend NOT VERIFIED.
Длительное выполнение под нагрузкой, callback quiescence, real I/O retire,
network proof, HIL AP cycling отсутствуют. **FR-01 PARTIAL / BLOCKED**.
[ТЗ](docs/FR01_P6_HIL_TECHNICAL_SPEC.md),
[фактические результаты](docs/FR01_P6_HIL_VERIFICATION.md).

## S3-M1 — транзакционный account alert monitor, offline PASS (2026-11-03)

Ветка `lab/s3-account-alert-transaction`. До реализации зафиксирован
контракт/независимый oracle (`642872c`). В `firmware/esp32s3/main/`
добавлен чистый C11 компонент `s3_account_monitor`: принятие только
externally validated_complete=1, явное approved baseline, отслеживание
added/removed/changed и pending alerts. При неуспешном/неверном ACK
baseline не продвигается; pending нельзя перезаписать. Test-driven
host/ASan/UBSan/Clang PASS, независимая матрица 1024 случаев/2432
события; 11 имеющихся S3/FR01 runner regression PASS. Сборка
ESP-IDF 5.5.6 S3 PASS, .bin 204720 bytes. Работающая C3 не менялась.

**Блокеры:** реальный Dahua parser всегда validated_complete=0,
внешнее owner_approved не аутентифицировано, нет Telegram HTTPS sender,
secure provisioning, encrypted secret storage и durable outbox. S3 app_main
остаётся только диагностикой PSRAM; firmware, Flash, USB/UART,
Wi-Fi/Dahua/TG в этом этапе не затрагивались. Никаких production
обещаний/мониторинга после сборки нет. См. docs/S3_ACCOUNT_MONITOR_STAGE1_SPEC.md,
docs/S3_ACCOUNT_MONITOR_STAGE1_VERIFICATION.md.

## S3-M2A — Telegram HTTPS adapter и verified Bot API ACK, offline PASS (2026-11-03)

В ветке `lab/s3-m2-telegram-ack-contract` на базе S3-M1 до кода
зафиксированы ТЗ/oracle (525ff55), затем созданы C11 Telegram codec,
проверка `ok=true`+message_id+matching numeric chat.id, ограниченный
POST adapter через ESP-IDF `esp_http_client` и certificate bundle.
Интеграция с `s3_account_monitor_ack` срабатывает лишь после успешной
проверки; ошибки транспорта и JSON оставляют прежнее событие pending.
Ветка commit кода 47a1cc9, последующий bound shallow JSON allocations a2c0c54.

12 host regression runners (S3/FR01) PASS, M2A ASan/UBSan/Clang,
4000 malformed fuzz, injected HTTPS failures, negative compile guard
для SDK DEBUG/VERBOSE PASS. ESP-IDF 5.5.6 S3 `reconfigure build size`
PASS: .bin 204720 bytes; LOG_MAXIMUM_LEVEL=3. В pinned SDK
ESP_LOGD может печатать HTTP request-line с Bot token в URL path:
compile guard запрещает будущую DEBUG-сборку M2A.

S3 app_main по-прежнему только диагностическая PSRAM, M2A в неё
не запускается, тест с реальным Telegram/Dahua/ESP32 не проводился.
Нет verified full Dahua snapshot (validated_complete=0), authenticated
provisioning, NVS encryption, durable outbox, real safe network executor
или FR-01 no-reboot Wi-Fi HIL. C3/прошивки/Flash/секреты не затронуты.
**M2A OFFLINE PASS / PRODUCTION BLOCKED**.
См. docs/S3_M2A_TELEGRAM_VERIFICATION.md.

## S3-M2B-1 — RAM outbox / bounded retry controller (2026-11-03)

В отдельной ветке `lab/s3-m2b1-ram-outbox` сначала зафиксировано ТЗ
и independent oracle (`0b2d102`), затем реализован offline C11
`main/s3_alert_outbox.{c,h}` (`78b9665`). Он использует M1
pending FIFO до 128 событий без повторного копирования, выдаёт
уникальные ticket для отправки, защищает от неверного/stale ACK,
revoke и late completion, ограничивает backoff 1/2/4/8/16/32/60 s,
останавливает новые попытки после 8 failures без потери pending.
Отдельно различаются NOT_READY, IDLE, STALLED, EXHAUSTED и FAULT.
Отмена I/O **не** равна освобождению TCP/TLS: до явного
`io_retired=true` повтор невозможен; настоящий executor отсутствует.

Host ASan/UBSan, Clang Analyzer PASS; independent matrix 65 536 patterns
(58 975 success, 6 561 terminal retained), S3/M1/M2A/FR01
regressions 13 runner PASS. ESP-IDF v5.5.6 S3 build/size PASS:
.bin 204720 bytes, M2B-1 object compiled. ELF runtime symbol
не включён, т.к. app_main не вызывает модуль. C3/реальная S3/Flash,
Wi-Fi/Dahua/Telegram не затронуты.

НЕ реализовано: durable encrypted storage, recovery after reboot/power
loss, authenticated provisioning, actual socket retirement,
real read-only Dahua completeness и FR-01 no-reboot HIL.
**M2B-1 RAM scheduler PASS; durable outbox / production BLOCKED.**
Подробности: docs/S3_M2B1_RAM_OUTBOX_VERIFICATION.md.

## Документация следующих семи S3 этапов (2026-11-03)

В отдельной ветке `docs/s3-seven-stage-implementation-plan` составлен
план N1..N7 по существующим PRD/SEC/T301/FR01/M1/M2A/M2B-1,
с подробными шагами N1–N4, негативной матрицей тестов, gates
HOST/HIL/PRODUCTION, разграничением разрешённых и запрещённых
операций и evidence template. Документация-only, исходники,
Flash, eFuse, UART, C3, Dahua и Telegram не затрагиваются.

Отдельно отмечен blocker N2: текущий M1 ACK немедленно
продвигает RAM baseline; перед durable storage понадобится
проверенный commit protocol/минимальная ревизия контракта.
Фактическая отправка с Mac доказана только снимком экрана
владельца, отправка непосредственно с S3 не проверена.
Ни один из этапов N1–N7 из-за этого документа не DONE.
См. docs/S3_SEVEN_STAGE_EXECUTION_PLAN.md и
S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md.

## Объединённый мастер-промпт S3-N1–N7 (2026-11-03)

Ветка docs/s3-unified-master-prompt. В
`docs/S3_UNIFIED_MASTER_PROMPT.md` объединены единый запрос агента,
полный текст плана N1–N7 и подробные чек-листы всех N1–N7.
Исходные документы сохранены для истории/трассировки.
Это **только документ**: никаких действий с firmware, Flash,
NVS, eFuse, реальной S3, C3 или Dahua не выполнено.
Один запрос не позволяет обходить независимые gates и отдельные разрешения.

## Уточнение единого промпта — полная детализация N5–N7 (2026-11-03)

В docs/S3_UNIFIED_MASTER_PROMPT.md добавлен полный детальный B3
с N5 (Dahua read-only/complete snapshot), N6 (E2E monitoring/durable ACK)
и N7 (hardware security/OTA/release gates). N5–N7 получают
равноправные проверяемые подзадачи, HOST/HIL/release критерии.
Это документационный этап: проверки реальных устройств НЕ проводились.

## Выполнение единого S3 N1–N7 мастер-плана: N1A/N2A offline (2026-11-03)

Ветка `lab/s3-n1-provisioning-model` создана от `c2c9279`
(чистое дерево перед началом). N1A: ТЗ/oracle `d39c2fe`,
реализация pure C11 `s3_provisioning_policy.c/h` `f97c1d6`.
Валидация versioned Config **только с ссылками на секреты**,
контроль короткого maintenance, внешнего verifier callback,
nonce/epoch, max 3 auth attempts и ошибок secure-store mock.
4000 malformed config fuzz, negative TTL/rollback/overflow,
ASan/UBSan/Clang Analyzer PASS; ESP-IDF v5.5.6 build PASS.

N2A: до кода ТЗ/oracle `6afc9c4`, затем `646897b`
checkpoint transaction над M1. Approve/observe/ACK сначала
применяются к отдельной static scratch M1, потом внешняя
`persist` с generation; live продвигается только после
`persist=true`. В случае неопределённого результата запись
не повторяется вслепую: STORE_AMBIGUOUS+BLOCKED.
Дополнен shape validator recovered pending/count/token/strings,
выполнены host ASan/UBSan/Clang, corruption+two-event+reboot
mock tests. Это НЕ настоящий durable outbox/NVS/power-loss HIL.

ESP-IDF v5.5.6 S3 `idf.py -DIDF_TARGET=esp32s3 reconfigure build size`
PASS: `dahua_guard_s3_lab.bin` 0x31fb0 bytes, image size 204601B;
19 host regression runners S3/FR01 PASS, 0 FAIL, включая T104D/T201C/T201F/FR01, после финального review.
Исходный `app_main.c` не существует: действительный файл
`main/main.c` НЕ изменён и по-прежнему запускает только
PSRAM diagnostics; модули N1/N2 не активируются. Рабочая C3,
ESP32-S3, Flash/NVS/eFuse/UART, Wi-Fi, Dahua, Telegram не
затрагивались ни одним новым live действием.

Верифицировано в sdkconfig: `CONFIG_NVS_ENCRYPTION`,
`CONFIG_SECURE_BOOT`, `CONFIG_SECURE_FLASH_ENC_ENABLED`
не включены. N1B архитектурная рекомендация использовать
поддерживаемый защищённый Espressif provisioning protocol
и реальный аппаратно подтверждённый key source;
выбор транспорта и аппаратная проверка пока BLOCKED.

**Статус:** N1A HOST/BUILD PASS; N2A HOST/BUILD PASS;
N1 whole/BLE-USB owner authentication/real NVS, N2 whole/durable
backend, N3 no-reboot HIL, N4 S3 Telegram HIL, N5 real Dahua,
N6 E2E, N7 production hardening — NOT IMPLEMENTED/BLOCKED.
См. docs/S3_N1A_PROVISIONING_POLICY_VERIFICATION.md,
docs/S3_N1B_PROVISIONING_BACKEND_DECISION.md,
docs/S3_N2A_CHECKPOINT_TRANSACTION_VERIFICATION.md.

## S3 Autopilot — безопасный автоматический прогон (2026-11-03)

Скрипт tools/s3_autopilot.py, спецификация docs/S3_AUTOPILOT_SPEC.md, отчёт docs/S3_AUTOPILOT_VERIFICATION.md. После двух диагностированных ошибок окружения Python 3.9/ESP-IDF 3.11 и отсутствующего /usr/local/bin в PATH исправлен build-wrapper. Реальный итоговый прогон: 19 host runners PASS, 1 ESP-IDF v5.5.6 build PASS, .bin 204720 байт; всего 20 PASS. 19 unit-тестов скрипта PASS. JSON отчёт локально в build/s3-autopilot/; HIL NOT RUN. Режимы inspect-esp и probe-dahua не запускались на реальных устройствах. Секреты, C3, Dahua accounts, Flash/eFuse/NVS не затрагивались. Все N1..N7 release gates остаются BLOCKED/NOT VERIFIED.

## S3-N1B0 — fail-closed аппаратный security-preflight, host/build (2026-11-03)

В ветке `lab/s3-n1b-hw-posture-gate` на базе lab/s3-safe-autopilot
предварительно зафиксированы ТЗ и oracle (a52de76).
Pure C11 `s3_n1b_security_gate` требует семь независимых подтверждений;
отсутствие/неверное значение запрещает доступ. Compile-only
ESP-IDF adapter использует esp_secure_boot_enabled() и состояние Flash
Encryption Release из SDK v5.5.6; пока CONFIG_NVS_ENCRYPTION не включён,
NVS=NO, а ключи/владелец/readback=UNKNOWN.

ASan/UBSan/Clang, 4096 corruptions, host-config ON/OFF PASS.
Python autopilot unit 19 PASS; full regression 20 host + IDF build = 21 PASS,
0 FAIL, .bin 204720 B. Отчёт на Mac:
build/s3-autopilot/report-20261103T063047Z-57518.json.
Один промежуточный unit FAIL из-за расширения quick runner 2→3
проверен и исправлен обновлением контракта теста (4 вызова с build);
итоговый повтор 19 PASS.

C3, S3 app_main, sdkconfig, Flash/eFuse/NVS, сеть, Dahua и Telegram
не изменялись; N1B0 объект компилируется, но не связан с ELF runtime.
Secure Boot/Flash/NVS реально НЕ активированы. HIL, external crypto
owner identity, encrypted durable storage, power-cut/OTA не проверены.
**N1B0 HOST+BUILD PASS; весь N1–N7 остаётся BLOCKED.**
[Доказательства](docs/S3_N1B0_SECURITY_POSTURE_VERIFICATION.md).

## S3-N1B1/N2B0 follow-up, 2026-11-03 (OFFLINE / COMPILE-ONLY)

Branch `lab/s3-n1b1-n2b-offline`. Pre-code spec/oracle in
`docs/S3_N1B1_N2B0_OFFLINE_SPEC.md`.
Added HMAC existing-keys-only secure NVS adapter; current Kconfig OFF so
no secure store or key provisioning is enabled. Added two-slot checkpoint
recovery *model* with externally supplied authenticity and trusted floor,
2000 corruptions/negative cases PASS and Clang Analyzer PASS.
`/usr/bin/python3` autopilot unit 19/19; full autopilot 21 host runners
+ ESP-IDF build = 22/22 PASS, S3 diagnostic .bin 204720 B.
Report: `build/s3-autopilot/report-20261103T124459Z-87058.json`.
N1B1/N2B object compiled but absent from runtime ELF. N2B selector
review correction: legitimate prior committed slot allowed under latest floor;
standalone rerun PASS.

No ESP32 access/Flash/eFuse/NVS writes, USB/UART open, Wi-Fi/Dahua/Telegram
requests or live account changes. N1 and N2 durable still blocked;
N3 reboot-free Wi-Fi recovery, N4 Telegram HIL, N5 Dahua full snapshot,
N6 end-to-end, N7 hardening NOT DONE.
[Evidence](docs/S3_N1B1_N2B0_OFFLINE_VERIFICATION.md).
[Future HIL gates](docs/S3_N3_N4_N5_HIL_GATES_2026_11_03.md).

## S3-N2B1 — offline canonical checkpoint codec + M2B→N2A ACK (2026-11-03)

Отдельная lab ветка lab/s3-n2b1-codec-offline на базе 6249ee7.
ТЗ/oracle + scoped execution prompt зафиксированы ДО кода коммитом
423457f. Реализованы pure C11 LE codec V1 (M1 baseline/candidate/pending,
epoch/gen, bounded 27816 bytes, zero-padding), hostile input rejection
и host-only M2B ACK callback через N2A, без app_main integration.

Обнаружен реальный RED: callback возвращал true, не изменяя голову M1;
M2B ошибочно принимал ACK (test exit 134). Исправлена проверка
postcondition head advancement; повторные host-тесты PASS.
2000 model bit corruptions: 1845 reject / 155 structurally valid —
shape НЕ integrity. Mock persistence не означает durable Flash.

Новые ASan/UBSan/Clang tests PASS, legacy outbox 65536 matrix PASS,
Python autopilot 19/19 unit PASS, final full offline autopilot
22 host runners + ESP-IDF v5.5.6 build = 23/23 PASS.
Итоговый отчёт:
build/s3-autopilot/report-20261103T151151Z-2785.json.
Diagnostic .bin = 204720 bytes, no device flashing.
C3, main/main.c, sdkconfig, partitions, Flash/NVS/eFuse,
UART, live Dahua/Telegram и физический ESP32 не изменялись.

Отсутствуют: authenticated/encrypted power-loss backend, anti-rollback,
durable retry/ticket ledger, защищённое provision/key-store, N3 no-reboot HIL.
Весь N2 durable и S3-N1..N7 release остаются BLOCKED/NOT VERIFIED.
Подробности: docs/S3_N2B1_OFFLINE_VERIFICATION.md.

## S3-N1B2/N2B2 — подготовка следующего этапа (2026-11-03, DOCS ONLY)

Создано ТЗ защищённого device-bound key/store, AEAD envelope для
N2B1 checkpoint, двухслотового commit/recovery и fail-closed
rollback policy, без ложного предположения, что NVS XTS или HMAC
provider автоматически дают приложение AEAD и свежесть данных.

Создан независимый oracle: 18 N1 host + 32 N2 host + 12 HIL сценариев
(все это ожидаемые проверки, НЕ выполненные результаты).
Проверены исходники N1B1/N2A/N2B0/N2B1, pinned ESP-IDF v5.5.6
headers для NVS/HMAC и esp_random, текущие sdkconfig flags OFF,
partition table SINGLE_APP. ТЗ в docs/S3_N1B2_N2B2_TECHNICAL_SPEC.md,
oracle в docs/S3_N1B2_N2B2_TEST_ORACLE.md.

Изменения ограничены Markdown/проектным учётом; никаких новых
N1B2/N2B2 тестов или ESP-IDF builds в этом сеансе не запускалось,
C3/S3 hardware, Flash/eFuse/NVS/UART, Wi-Fi, Dahua и Telegram не
затронуты. N1B2/N2B2 IMPLEMENTATION NOT STARTED; HIL NOT RUN;
production всё ещё BLOCKED.

## S3-N1B2 — host-only fail-closed model, 2026-11-03

Исходная ветка docs/s3-n1b2-n2b2-spec, baseline e98d2cc, clean.
В существующем ТЗ и oracle до кода: 18 N1 + 32 N2 host expectations,
12 HIL gates. Добавлен ADR об отсутствии подтверждённого key/floor.
C11 s3_n1b2_store_model.c/h моделирует preflight и частичный lifecycle
с synthetic evidence; всегда возвращает максимум MODEL_ONLY и никогда
не допускает production. main/main.c, C3 и SDK не изменялись.
Тест test_n1b2_store_model.c: 10 000 corruptions, 11 fault variants;
ASan/UBSan/Clang Analyzer PASS. Python autopilot units 19/19 PASS.
Full /usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty:
23 host runners + IDF v5.5.6 build = 24/24 PASS, firmware binary
204720 bytes. Локальный отчёт:
build/s3-autopilot/report-20261103T162626Z-10026.json.
CONFIG_SECURE_BOOT, CONFIG_SECURE_FLASH_ENC_ENABLED,
CONFIG_NVS_ENCRYPTION disabled; hardware_hil=NOT_RUN.

Не проверены: реальные cryptographic keys, owner identity, NVS secure
lifecycle, N2B2 authenticated payload/nonce/rollback, all HIL,
durable ACK, Wi-Fi/Dahua/Telegram. Ключевой ADR OPEN; N1B2
full/N2B2 full и production BLOCKED. Не было Wi-Fi/Dahua/Telegram
network action, Flash/NVS/eFuse/UART или hardware flashing.
Подробности: docs/S3_N1B2_HOST_MODEL_VERIFICATION.md.

## S3-N2B2 — AES-256-GCM + two-slot host MODEL (2026-11-03)

Ветка lab/s3-n2b2-aead-host-20261103 от 2548ac4.
Doc-first ADR + oracle: commit 6f44275.
Добавлены bounded envelope (27912 B maximum), separate AEAD
marker, single-owner two-slot model, fake IO with erase/readback,
nonce+floor ports, compile-only MbedTLS adapter. app_main unchanged.
Known-answer AES-256-GCM published BoringSSL vector, authenticated
header/marker/ciphertext, malformed payload and 10 000 mutations:
ASan/UBSan/Clang PASS; 12 offline fault variants + third-slot crash PASS.
Measured x86_64 host workspace sizeof=141248 B, monitor=28736 B;
это не ESP32 runtime memory. Python autopilot unit 19/19 PASS.

Full offline autopilot 2026-11-03:
24 host runners + ESP-IDF v5.5.6 build = 25/25 PASS,
report build/s3-autopilot/report-20261103T165406Z-14948.json,
firmware binary=204720 bytes. Три N2B2 objects скомпилированы,
но xtensa-esp-elf-nm для diagnostic ELF: 0 s3_n2b2 symbols.
No physical board/USB/UART/Flash/NVS/eFuse/network/Dahua/Telegram
interaction. sdkconfig Secure Boot/Flash/NVS Encryption OFF.

**Только offline host+build этап DONE.** N2B2 production durable
BLOCKED: нет device-bound AEAD key, independent unique nonce,
trusted nonrollback floor, M2B retry ledger и HIL. Полный релиз
не выполнен; auto-delete OFF. Авторизация Dahua — следующий
отдельный read-only этап только после безопасного доступа,
без записи секретов. [Отчёт](docs/S3_N2B2_AESGCM_OFFLINE_VERIFICATION.md).

## T-202-H1 — HTTPS-only Mac read-only RPC2 probe, OFFLINE PASS (2026-11-03)

Исходный HEAD ef7e727 (clean), новая ветка
lab/t202-readonly-auth-preflight-20261103. ТЗ/oracle до кода
commit 1e68ef1. Native Mac утилита только для read-only HTTPS
использует существующий C RPC2 engine, без переписывания методов.
Bounded libcurl POST, cert chain+hostname validation, CA PEM,
fixed RFC1918 IPv4, CURLOPT_RESOLVE, no proxy/redirect/HTTP fallback,
5s request/3s connect; --allow-live требует local interactive TTY,
секреты не передаются в argv/env/Git, transient buffers wiped.
Реальная XVR HTTPS и доступность НЕ подтверждены.

Первый negative runner обнаружил, что macOS inet_pton принимает
'010.1.1.1' (неканонический IPv4): RED. Добавлен строгий
decimal-octet parser + leading-zero reject, исходный тест сохранён;
повторный host ASan/UBSan+Clang Analyzer 8/8 PASS.
`sh tools/build_t202_readonly_probe.sh` PASS:
`build/t202-readonly-probe` 90224 bytes, chmod 700, в Git игнорируется.
19 Python autopilot unit tests PASS.
Full `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty`:
26/26 PASS (25 host + ESP-IDF v5.5.6 build),
report `build/s3-autopilot/report-20261103T173042Z-19439.json`,
diag .bin 204720 bytes, hardware_hil NOT_RUN.
Реальные Dahua requests, Telegram, Wi-Fi, Flash, eFuse, UART и HIL
НЕ выполнялись; app_main/C3/sdkconfig не менялись.
T202-H1 host-only DONE; LIVE AUTH, реальная проверка firmware/API/CA,
полнота users и безопасный Dahua маршрут всё ещё BLOCKED.
[Подробности](docs/T202_READONLY_AUTH_HOST_PREFLIGHT_VERIFICATION.md).

## S3-AD1 — автономный policy model, только host (2026-11-04)

User requirement: auto-delete — **основная функция**, а не optional;
после защищённой первичной настройки автономно без Telegram approval
на каждый случай. Продуктовый FR-11 поднят до P0. Это **не**
разрешение на непроверенные destructive запросы рабочему Dahua.

Ветка lab/s3-autodelete-policy-model-20261104, база clean 306cf18,
docs-first commit 574abd7. Реализована только
`firmware/esp32s3/main/s3_autodelete_model.[ch]`:
начальная owner-approved allowlist, fail-closed invalid/incomplete
snapshot, 2 эквивалентных последовательных наблюдения, запрет
для защищённых аккаунтов, контроль постоянства утверждённых
аккаунтов, максимум 2 simulated intents за эпоху, one-shot claim,
следующая полная re-observation и suspend при неопределённости.
`s3_ad_model_production_admitted()` всегда false.
app_main, Dahua read-only RPC2, Telegram и текущий монитор не изменены.

На Mac `sh firmware/esp32s3/tests/host/run_autodelete_model.sh`:
10 test groups/AD01–AD16+, ASan/UBSan/Clang Analyzer PASS.
`/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py`:
19/19 PASS. Full
`/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty`:
27/27 PASS (26 host runner + ESP-IDF v5.5.6 build),
`build/s3-autopilot/report-20261104T133504Z-39412.json`,
204720 bytes, hardware_hil=NOT_RUN. Compiled S3 object exists,
not called from app_main. Native sizeof(model)=10344 bytes.
Ни одного live delete/read-only auth, network RPC, Flash/eFuse/HIL
на текущем этапе. По критериям production auto-delete:
P0 BLOCKED из-за непроверенного completeness, write API, системы
защищённых пользователей, durable ledger и MITM при HTTP.
[Отчёт](docs/S3_AD1_AUTONOMOUS_DELETE_HOST_VERIFICATION.md).

Уточнение Dahua transport по выводу OpenSSL владельца от 2026-11-04:
TLS 1.2 на 192.168.0.202:443 и CA chain ранее прошли;
проверка -verify_ip 192.168.0.202 дала IP address mismatch,
поскольку серверный сертификат без IP SAN. Пользователь выбирает
HTTP, но это не означает отсутствие HTTPS в Dahua. HTTP без VLAN/ACL
оставляет критический риск MITM. В этом этапе новые сетевые
измерения не выполнялись: источник — присланный владельцем вывод.

## S3-TGCM1 — Telegram inbound commands, HOST/COMPILE PASS (2026-11-04)

Проверено в реально доступном Mac repo: начальное git clean, HEAD
92757bc, новая ветка lab/s3-telegram-commands-20261104.
Doc-first ТЗ/oracle commit cb5dfc0. Не менялись исходная
PSRAM diagnostic app_main, HTTP/Dahua read-only клиенты и секреты.

Реализовано compile-only: `s3_tg_commands.[ch]` strict getUpdates
decoder, owner from.id+private chat.id+not-bot, exact allowed
/start /help /status /users /alerts /mode /pause, остальных
опасных команд нет; `s3_tg_updates_https.[ch]` TLS 1.2+
CA bundle+hostname, bounded GET, no redirects/HTTP fallback,
SDK DEBUG/VERBOSE build-block; `s3_tg_command_worker.[ch]`
verified sendMessage ACK + injected authenticated durable cursor,
durable safety-pause callback only. Никто не вызывает эти модули
из app_main. Нет setMyCommands на настоящем боте.

Host run:
`sh firmware/esp32s3/tests/host/run_tg_commands.sh` PASS:
parser+mock HTTPS+worker, ASan/UBSan, Clang Analyzer, compiled
negative SDK DEBUG guard. Написаны тесты чужих Telegram ID,
групп, изменённых сообщений, malformed JSON, duplicate keys,
overflow, replay, stale update ID, неверного reply ACK,
ошибок сети/тайм-аутов, failures of durable callbacks.

Обнаружено: cJSON допускает неэкранированный control byte внутри
строки в JSON; добавлен pre-parse raw validation и тест reject.
В fake HTTPS тесте уточнена разница между неполученным response
буфером и полученным частичным response, который обязателен к wipe.
Тесты по сути требований сохранены.

`/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py`:
19/19 PASS.
Финальный `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty`:
28/28 PASS (27 host runners + IDF v5.5.6 build);
report `build/s3-autopilot/report-20261104T150813Z-52053.json`,
S3 diagnostic firmware 204720 B, HIL NOT_RUN.
Compile-only new objects created, не активированы в ELF app_main.

Telegram token, реальный Telegram API, ESP32-S3 Wi-Fi/HIL, Dahua,
Flash/NVS/eFuse, реальная автоудаление НЕ ВЫПОЛНЯЛИСЬ.
Нет owner provisioning, network owner task, protected durable
cursor+pause; /pause только model request, реальный bot не
реагирует. Любое включение auto-delete остаётся отдельно
BLOCKED по P0 на Dahua API/completeness/HTTP MITM.
Документация: docs/S3_TGCM1_COMMANDS_SPEC.md,
docs/S3_TGCM1_COMMANDS_OFFLINE_VERIFICATION.md.

## S3-TGCM2 — Telegram owner-loop/secure cursor/menu, offline (2026-11-04)

Branch `lab/s3-tgcm2-owner-cursor-20261104`, исходно clean
HEAD 9cb5a56; ТЗ до реализации commit 033cb2e.

Исполнено на Mac без реальной сети/ESP32: `s3_tg_owner_loop.[ch]`
(single-owner bounded getUpdates, volatile token borrowed from future
authenticated owner provisioning, monotonic network epoch admission,
verified bot ACK before durable cursor, bounded retry, sticky fault,
13,000 bytes native host static workspace); `s3_tg_secure_cursor.[ch]`
(guard_sec only, existing encrypted NVS blob, 1-way monotonic update,
owner+generation binding, commit/reopen/readback, current security
Kconfig OFF => отказ без NVS доступа); `s3_tg_bot_menu.[ch]` и
`s3_tg_bot_menu_https.[ch]` (static scoped setMyCommands 7 safe
commands, compile-only TLS); `s3_tg_owner_service_espidf.[ch]`
(реальное связывание existing SDK HTTPS getUpdates/sendMessage
и secure cursor через injected network/owner callbacks, без
создания task/открытия сети в prepare).

Запущено:
- `sh firmware/esp32s3/tests/host/run_tg_owner_cursor.sh` PASS,
  ASan/UBSan + Clang Analyzer, unit-фикстуры событий,
  негативные сетевые / NVS / POST / owner / pause / menu сценарии;
  debug/verbose SDK compile guard проверен по ожидаемому отказу.
- `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py`:
  19/19 PASS.
- `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty`:
  29/29 PASS (28 host runner + ESP-IDF v5.5.6 build).
  Финальный JSON `build/s3-autopilot/report-20261104T170527Z-64202.json`,
  binary 204720 bytes, hardware_hil=NOT_RUN.
- `git diff --check` и scoped secret scan: см. финальный commit.

Компоненты присутствуют в S3 build objects, но `app_main`
остаётся ненаселенным сетевыми функциями, ни один реальный Bot API
вызов включая setMyCommands, ни HIL / Wi-Fi / NVS / Flash / eFuse /
Dahua / Telegram не был выполнен. Реальная защищённая прошивка
с доступом к Bot API **НЕ ДОСТУПНА**: нет заводского owner provisioning,
encrypted token, initialized guard_sec/HMAC, authenticated bootstrap
cursor, verified no-reboot network owner и durable pause/HIL.
Текущий config отключает Secure Boot/Flash/NVS encryption;
`s3_tg_service_prepare` обязан отклонить открытие.
Отдельно пройденные host mocks НЕ доказывают криптографическую
защиту/Flash durability/полный production commit.
[Отчёт](docs/S3_TGCM2_OWNER_CURSOR_OFFLINE_VERIFICATION.md).

## S3-TGCM3 — Protected provisioning & read-only hardware inventory (2026-11-04)

Ветка `lab/s3-tgcm3-provisioning-preflight-20261104`, base 7d5f847.
ТЗ до кода в doc-first commit `f0e1ee4`.

Созданы `s3_tg_bootstrap_model.[ch]` (owner/physical proof
**только mock assumption**, one-shot staged credentials + cursor,
strict token/owner/gen/cursor, two readback, zeroize secret, sticky
fault и unconditional false production gate), плюс
`s3_tg_secure_owner_store.[ch]` (versioned encrypted NVS guard_sec,
credential token/owner-bound gen, write once, commit/reopen/readback,
no overwrite, no default NVS fallback).
`s3_tg_secure_cursor_seed_once` создан только как compile-only
одноразовая начальная запись (existing cursor never overwritten).
SDK v5.5.6, CMake и офлайн автопилот обновлены.

Mac offline tests:
`sh firmware/esp32s3/tests/host/run_tg_bootstrap.sh` PASS
P01–P10 (ASan/UBSan + Clang Analyzer, Kconfig ON/OFF mocks,
corrupt, partial/ambiguous commit, duplicate stage, zeroize).
`/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py`
19/19 PASS. Два предварительных full autopilot: 30/30 PASS,
JSON `build/s3-autopilot/report-20261104T181941Z-71350.json`
и `build/s3-autopilot/report-20261104T182140Z-72915.json`.
После независимого review исправлено поведение duplicate stage /
missing callbacks → sticky FAULT и проверен нулевой хвост token
buffer перед NVS write. Финальный full offline autopilot **30/30 PASS**,
JSON `build/s3-autopilot/report-20261104T182956Z-77850.json`,
firmware 204720 bytes, `hardware_hil=NOT_RUN`.

Реальная non-invasive аппаратная проверка: Mac видит существование
`/dev/cu.USB_SERIAL_REDACTED` и `/dev/tty.USB_SERIAL_REDACTED`.
Ни один порт не открывался. Старый Flash backup на Mac — 16,777,216
bytes, permission 600; SHA-256:
`d73b6dd5a15e469a30629798664fb6e9e5c0ee30ef2679d75858d97a72b6fb15`.
Содержимое не выгружалось; восстановление НЕ тестировалось.

Не было flash/write/erase/reboot, NVS/eFuse, реального Telegram
API, `setMyCommands`, Dahua, физической HIL, power-cut/OTA и
protected owner token provisioning. Current S3 sdkconfig security
features OFF, single-app. Сам `app_main` не подключён к Telegram.
Новый код не считается работоспособным на реальном hardware и
не доказывает security/protected storage без hardware proof.
[Отчёт](docs/S3_TGCM3_PROVISIONING_PRECHECK_VERIFICATION.md).

## S3-TGCM4 — offline PASS; production BLOCKED (2026-11-04)

Base2a561de, branch lab/s3-tgcm4-owner-recovery-20261104, doc-first808a73a.
Добавлены one-shot HMAC transcript core/SDK adapter, stopped-only NVS pause,
полная owner/cursor/pause boot validation до публикации token. Усилен
N1B1 protected-init lifecycle (SDK early-success обход устранён), runtime
TGCM gate проверяется повторно после prepare. Частичная запись блокируется
без auto-erase/repair. Schemas TGCM2/3 не менялись, app_main diagnostic.

TGCM4 ASan/UBSan/Clang и TGCM2/3 regression PASS; Python19/19 PASS.
Full offline Autopilot31/31 PASS: build/s3-autopilot/report-20261104T185725Z-84026.json.
ESP-IDFv5.5.6 SHA880a203ae603d08a94d06aa01e0d6761958e5e9e; SDK clean.
Дополнительно5 target TUs security-ON compile PASS; bin204720 B,
DIRAM59843 B. Stack recover208 B — только static own frame, не HIL.
USB metadata/backup metadata only; no serial/reset/Flash/NVS/eFuse/API.

Physical verifier/onboarding coordinator, authenticated state/independent
floor, real safety stop/drain, FR-01/TLS retirement и hardware HIL BLOCKED.
Реальная авторизация/защита/Telegram NOT RUN; secret provision не выполнен.
[Результаты и полный scope](docs/S3_TGCM4_OWNER_RECOVERY_VERIFICATION.md),
[HIL](docs/S3_TGCM4_HIL_PLAN.md).

## S3-UART-R1 — пассивный аппаратный UART, 2026-11-05

По явному разрешению владельца выполнен **один** 12-секундный
сеанс чтения ESP32-S3 UART 115200 на Mac. `pyserial 3.5`,
запрошены `dtr=False`/`rts=False`, без serial writes,
Flash/NVS/eFuse/ROM/Telegram/Dahua. `PORT_OPEN_OK` →
`PORT_CLOSED`. Во время сеанса 01:35:27–01:35:40 UTC
получено 4609 bytes / 88 lines, в том числе два ROM boot
signatures: **reset мог произойти при serial open**, причину
не подтверждали, намеренно reset не выдавали. Raw UART
не сохранён и не публиковался; 66 неизвестных строк отфильтрованы.

Подтверждено на живом UART: Dahua Guard S3 PSRAM diagnostic,
ESP-IDF v5.5.6, dual-core, chip revision 2,
PSRAM initialized=true, 8388608 bytes, PSRAM free 8386156,
internal 8-bit heap total 402380/free 384880/largest 319488.
Обнаружены `T104C_SMALL_PASS` (4 раза) и
`T104C_PATTERN_PASS`, но не получен конец T104C/T104D:
**полный PSRAM HIL не подтверждён**.

Не запускали ROM security info, аппаратные Flash/eFuse/NVS,
другие сбросы, Telegram/Dahua, secure HIL. Видимый код
похож на diagnostic app_main, но on-device ELF commit/hash
не подтверждён. Telegram/автоудаление остаются выключены.
Текущие исходники/прошивка не изменялись. Отдельная ветка
`lab/s3-uart-readonly-20261105`.
[Подробный протокол](docs/S3_UART_READONLY_HIL_20261105.md).

## S3-SEC-ROM-A1 — неинвазивный аудит, 2026-11-05

Base7fb1182 clean; ветка audit/s3-security-rom-preflight-20261105,
ТЗ e96240a. SDKv5.5.6/SHA880a203ae603d08a94d06aa01e0d6761958e5e9e clean.
Project tools5.6.0, IDF tools4.12.0; syntax различается. USB node присутствует,
lsof не нашёл holders. Старый16MiB/mode600 backup SHA256 повторно совпал
с d73b6dd5a15e469a30629798664fb6e9e5c0ee30ef2679d75858d97a72b6fb15.
Только metadata/hash/source/help и virtual selective28-field summary.
Serial/reset/ROM/device writes НЕ выполнялись. Текущие eFuse/SB/FE/HMAC
UNKNOWN, старое OFF и текущая sdkconfig не являются новым hardware proof.
Подготовлены exact ROM команды и отдельный R1 consent boundary; возможны
serial-open reset и штатные volatile watchdog register writes.
[Отчёт](docs/S3_SECURITY_ROM_AUDIT_VERIFICATION_20261105.md),
[ROM/HIL план](docs/S3_SECURITY_ROM_DIAGNOSTIC_PLAN_20261105.md).

## S3-SEC-ROM-R1 — разрешённое чтение2026-11-05
Два serial/ROM сеанса разрешены владельцем, tools5.6.0.
03:28:51/03:29:10UTC: security-info и selective28-field summary exit0.
SB OFF, FE OFF, SPI_BOOT_CRYPT_CNT0, WR_DIS/RD_DIS0, SECURE_VERSION0;
KEY_PURPOSE0..5 USER, не доказательство пустых блоков.
HMAC-based protected store hardware gate не проходит.
default-reset entry, no-stub, hard-reset exit выполнены;
post-reset app boot NOT VERIFIED, третьего UART открытия не было.
Flash/NVS/eFuse writes/key generation/security enable НЕ выполнялись.
[Полный протокол](docs/S3_ROM_SECURITY_READ_VERIFICATION_20261105.md).

## S3-TGCM5 — статический production-intent (2026-11-05)

База HEAD3552b8e, исходная ветка audit/s3-rom-security-read-20261105
clean; новая lab/s3-tgcm5-production-profile-offline-20261105.
Документационный коммит 62fcaf7. Добавлены JSON/CSV кандидатной
разметки 16 MiB, не подключённые к sdkconfig/CMake. Текущая прошивка
продолжает использовать single-app 0x8000 и выключенные security flags.

gen_esp32part.py ESP-IDF v5.5.6 с --secure v2, --offset 0x10000,
--flash-size 16MB принял кандидат: ota_0/ota_1 по 7 MiB,
guard_sec 32 KiB, binary partition table 3072 байта.
Host-validator: 31/31 PASS; корректный профиль VALID/BLOCKED,
--require-release exit3. Autopilot Python19/19 PASS.
TGCM4 recovery ASan/UBSan/Clang PASS.

Две первые попытки диагностической сборки не состоялись из-за PATH
(не обнаружен cmake; затем Python3.14 вместо 3.11). После исправления
PATH idf.py build и idf.py size успешны: bin0x31fb0 (204720 байт),
DIRAM59843 байт, bootloader0x4ff0. Это НЕ production-сборка/HIL.

В ходе TGCM5 не было serial/reset/ROM, операций с Flash/NVS/eFuse,
Telegram/Dahua, включения security, signed OTA и аппаратных проверок.
Production BLOCKED: ROM SB/FE OFF, неизвестно содержимое KEY blocks,
нет независимого rollback floor, factory/recovery/FR-01/stop-drain/HIL.
[Отчёт](docs/S3_TGCM5_VERIFICATION_20261105.md).

## S3-TGCM6 — factory trust/floor offline (2026-11-05)

Вход: TGCM5 clean / HEAD eb64a7e. Новая ветка
lab/s3-tgcm6-factory-floor-offline-20261105. ТЗ, ADR, oracle
зафиксированы до кода commit355362a. SDK v5.5.6 SHA
880a203ae603d08a94d06aa01e0d6761958e5e9e.

Созданы profiles/tgcm6/factory-template.json,
tools/tgcm6_factory_floor_model.py, тесты и отчёт.
Блоки eFuse не назначены; KEY_PURPOSE USER не считается EMPTY.
Валидатор TEMPLATE_VALID/RELEASE_BLOCKED; --require-release exit3.
Recovery model даже при MODEL_MATCH остаётся STOPPED;
rollback обоих mock (snapshot,floor) может дать MODEL_MATCH.

TGCM6 53/53 PASS; суммарно с TGCM5/autopilot 103/103 PASS;
TGCM4 recovery ASan/UBSan/Clang PASS. idf.py build и idf.py size
PASS только для диагностической single-app конфигурации; bin 204720,
DIRAM 59843 bytes; security OFF. Hardware/OTA/Telegram/Dahua НЕ проверялись.
В TGCM6 не открывали serial/ROM, не выполняли reset/Flash/NVS/eFuse,
network и Dahua delete. Production BLOCKED.
[Отчёт](docs/S3_TGCM6_VERIFICATION_20261105.md).

## TGCM9 — завершение host-only реализации на Mac (2026-11-05)

Ветка `lab/s3-tgcm7-9-offline-gates-20261105`. На Mac создан
`tools/test_tgcm9_power_cut_model.py`, проверен и исправлен
`tools/tgcm9_power_cut_model.py`: обязательный committed_generation
должен быть положительным int; pending_durable без pending_generation
даёт INVALID_INPUT. 32/32 TGCM9 unit tests, общие 185/185 PASS.
Матрица 168 синтетических power-cut/error случаев, 0 нарушений,
RELEASE_BLOCKED. TGCM4 ASan/UBSan/Clang recovery PASS.
Диагностические `idf.py build` и `idf.py size` PASS, DIRAM 59843,
size tool 204601 байт. В app_main модель не включена. Не было
hardware/Flash/eFuse/OTA/Telegram/Dahua или HIL.
[Полный отчёт](docs/S3_TGCM9_MAC_VERIFICATION_20261105.md).

## S3-TGCM10 — host HMAC receipt model (2026-11-05)

Исходная ветка lab/s3-tgcm7-9-offline-gates-20261105,
HEAD d204f2d, clean. Новая ветка
lab/s3-tgcm10-receipt-contract-offline-20261105.
ТЗ/oracle зафиксированы до кода commit e07106b.
ESP-IDF v5.5.6 SHA 880a203ae603d08a94d06aa01e0d6761958e5e9e.

Созданы tools/tgcm10_mock_receipt.py (only host) и tests.
HMAC binds canonical mock receipt/context, но не проверяет
реальную аппаратную монотонность. Старый полный tuple в модели
может пройти; MODEL_MATCH не открывает сеть/удаление.
Выполнены 46/46 TGCM10 тестов, 231/231 TGCM5-10+autopilot,
TGCM4 ASan/UBSan/Clang PASS, диагностический idf.py build
и idf.py size PASS: bin 0x31fb0 (204720 B),
DIRAM 59843 B. sdkconfig security OFF, single-app.
Никакого device/serial/reset/Flash/NVS/eFuse/HIL, OTA,
Telegram/Dahua. Production BLOCKED.
[Отчёт](docs/S3_TGCM10_VERIFICATION_20261105.md).

## NP-01 — host-only TCP/TLS lifecycle ledger (2026-11-05)

Заявленная исходная точка `lab/np00-np02-host-20261105`, `0aa43a3`
недоступна. Реальная чистая база `6264e6e`; создана ветка
`lab/np01-host-tcp-owner-from-6264e6e-20261105`.
ТЗ/oracle до кода: `5f13e7a`; реализация: `d1cbcf0`;
исправление найденного при ревью re-init bypass: `d39c4ce`.
NP-01: 29 C oracle + N30 static/symbol + 3 post-review tests PASS,
ASan/UBSan и Clang static analyzer PASS.
TGCM: 212 unit PASS. FR-01/P5: 30000 cycles PASS. S3 autopilot:
30/30 host PASS (первый прогон); повторный post-review прогон 30/30 PASS (exit 0), оба отчёта в
ignored build/s3-autopilot.
ESP-IDF v5.5.6 / 880a203a: baseline diagnostic build/size PASS,
образ 0x31fb0, DIRAM 59843 байт; NP-01 в прошивку НЕ встроен.
HIL, реальные TCP/TLS, Wi-Fi reconnect, Flash/eFuse и Dahua/Telegram
НЕ запускались. Production BLOCKED.
[Отчёт](docs/NP01_HOST_VERIFICATION_20261105.md).

## NP-02 — simulated executor retirement evidence (2026-11-05)

Начальная точка: `54de687`, чистая NP-01 ветка. Новая ветка
`lab/np02-host-executor-evidence-20261105`. ТЗ+oracle до кода
`592b7e5`; host-model `532c058`; post-review global fault
`3dad5eb`. NP-02: E01–E32 и S33–S35 PASS, ASan/UBSan и
Clang Static Analyzer PASS. Xtensa cross-compile PASS.
Повторные NP-01 тесты PASS; TGCM 212/212 PASS; S3 Autopilot
30/30 PASS дважды (до и после review, оба exit 0).
Диагностическая сборка IDF v5.5.6: первая одновременная сборка
FAIL на отсутствующем `build_properties.temp.cmake`, причина не
доказана. Последовательная `idf.py reconfigure build size` —
PASS, exit 0, DIRAM 59843, size tool 204601 байт. Это прежняя
диагностическая прошивка, NP-02 туда НЕ включён.
Проверена реализация ESP-IDF `esp_http_client_cleanup`: внутренний
return code close игнорируется. Реальный stop/drain/worker, HIL,
Wi-Fi и TCP/TLS не проверялись. Production BLOCKED.
[Отчёт](docs/NP02_HOST_VERIFICATION_20261105.md).

## NP-03 — SDK HTTP handle one-shot host check (2026-11-05)

Начало: NP-02 ветка, clean HEAD `7828f82`; создана
`lab/np03-http-sdk-lifetime-host-20261105`.
Oracle/ТЗ до реализации: `8591bb4`; код и тесты: `c8054f0`.
Host 30 original oracle scenarios + 3 review scenarios PASS (exit 0)
под ASan/UBSan; Clang analyzer/symbol audit PASS.
Два mutation-контроля игнорирования close/cleanup были
отвергнуты ожидаемыми negative assertions X15/X16.
ESP-IDF v5.5.6: отдельный NP-03 `idf.py build size` PASS (exit 0),
реальные SDK headers и исходники NP-03 скомпилированы; inert app_main.
NP-03 compile-only size tool 191433 байт, DIRAM 56371 байт,
изолированный sdkconfig с 2MB Flash — НЕ для физической S3.
Регрессия NP-01/NP-02 PASS, TGCM 212 PASS,
S3 Autopilot 30/30 PASS (report в ignored build/s3-autopilot).
Основная неизменённая диагностическая S3 `idf.py reconfigure build size`
PASS, размер по size tool 204601 байт, DIRAM 59843 байт.
В текущей прошивке NP-03 НЕ вызывается. Нет serial/Flash/NVS/
eFuse/OTA, real TCP/TLS, Dahua/Telegram или HIL.
Host mock VERIFIED, SDK compile-only, PRODUCTION BLOCKED.
[Отчёт](docs/NP03_SDK_LIFETIME_HOST_VERIFICATION_20261105.md).


## NP-04 — isolated SPSC owner queue with sticky faults (2026-11-05)

Исходная ветка NP-03, clean HEAD `65361f9`; новая ветка
`lab/np04-serialized-owner-queue-20261105`. ТЗ/oracle до реализации
коммит `bb482cb`; код, модель и тесты `a8fb619`;
security-review R36/R37 `b45a265`.
Host Q01–Q30 + review R34–R37 PASS, Clang/ASan/UBSan/static symbol
PASS, 30 000 events single-producer/single-consumer pthread,
три повторных host-прогона PASS. Три преднамеренных изменения
(игнорирование overflow, потери Wi-Fi, pending proof) были
выявлены исходными негативными тестами без изменения oracle.
IDF v5.5.6 отдельная NP-04 сборка/линковка PASS: настоящий
Xtensa `owner_queue.c.obj` проверен; inert app_main, size tool
191433 байт, DIRAM 56371. Не runtime оценка NP-04 (dead-strip).
Регрессии NP-01/NP-02/NP-03 PASS, TGCM 212/212 PASS,
S3 autopilot 30/30 PASS дважды (оба exit 0 после чистого Git).
Первую попытку autopilot Git guard отклонил с exit 2 из-за
незакоммиченных NP-04 файлов; защита не отключалась.
Основная S3 диагностическая `idf.py reconfigure build size` PASS,
size tool 204601 байт, DIRAM 59843; NP-04 в app_main НЕ подключён.
Реальный FreeRTOS MPSC, task join/callbacks, atomic admission
barrier, TCP/TLS и HIL НЕ проверены. Никаких Dahua/Telegram сетей,
Flash/eFuse/NVS/OTA/device операций. PRODUCTION BLOCKED.
[Подробный отчёт](docs/NP04_SPSC_OWNER_QUEUE_HOST_VERIFICATION_20261105.md).


## NP-05 — static FreeRTOS MPSC mailbox boundary (2026-11-05)

Реальная база clean NP-04 HEAD `225b9c0`; ветка
`lab/np05-freertos-mpsc-owner-20261105`. Замороженные ТЗ/oracle
до кода — `9539b66`, реализация — `c1f5c6b`.
M01–M32 и security review R37–R39 PASS, ASan/UBSan/Clang PASS.
Host MPSC: 4 pthread × 3000 событий, отсутствие пропусков и дубликатов
в пределах контролируемого mock-прогона. Четыре негативные мутации
overflow/receive fault/Wi-Fi loss/zero-wait были обнаружены тестами.
NP-01/NP-02/NP-03/NP-04 PASS; TGCM 212 tests OK; S3 Autopilot
30/30 PASS, exit 0; отчёт в ignored build/s3-autopilot.
ESP-IDF v5.5.6 target NP-05 последовательный `reconfigure build size`
PASS, код 0: реальный FreeRTOS static-queue adapter compiled,
inert `app_main`; отчёт `idf.py size` 191433 bytes/DIRAM 56371.
Обнаружены конкурентные сборки в одном каталоге с общим журналом;
их результат нельзя считать независимой проверкой. Отдельный
последовательный повтор прошёл; причина возможного сбоя не подтверждена.
Основная S3 `idf.py reconfigure build size` PASS, размер учитываемых
секций 204601 байт, DIRAM 59843; NP05 в main НЕ подключён.
HIL, реальный FreeRTOS task join, callback quiescence, TCP/TLS
cancel, OTA/Flash/NVS/eFuse, Dahua/Telegram НЕ запускались.
PRODUCTION BLOCKED.
[Отчёт](docs/NP05_FREERTOS_MPSC_MAILBOX_VERIFICATION_20261105.md).


## NP-06 — host worker safe-point / callback quiescence (2026-11-05)

Проверенный старт: NP-05 clean HEAD `e723882`; новая ветка
`lab/np06-worker-quiescence-20261105`. SPEC+oracle до кода
`e03b245`, модель и SDK harness `754f1c3`.
Host W01–W33 + security review R38–R42 PASS, ASan/UBSan/Clang PASS,
3 дополнительных host-прогона PASS. 3 мутации удаления STOP,
deadline и callback-count check пойманы тестами W14/W23/W16.
ESP-IDF v5.5.6 separate `idf.py build size` PASS, real Xtensa
`worker_contract.c.obj` и `sdk_worker.c.obj` подтверждены.
Isolated size tool 191433 байт, DIRAM 56371, inert `app_main`;
это не измерение live worker stack/heap.
Регрессии NP-01–NP-05 PASS; TGCM 212/212 PASS;
S3 Autopilot 30/30 PASS, exit 0 (report:
`build/s3-autopilot/report-20261105T205141Z-70729.json`).
Существующая S3 `idf.py reconfigure build size` PASS, exit 0,
size tool 204601 байт, DIRAM 59843. NP-06 в прошивку не подключён.
Реальное task join/exit, callback-unregister, TCP/TLS stop/drain,
HIL, OTA/eFuse/Flash и сеть Dahua/Telegram НЕ выполнялись.
Production BLOCKED.
[Отчёт](docs/NP06_WORKER_LIFETIME_HOST_VERIFICATION_20261105.md).


## NP-07 — host resource release evidence / SDK event API compile-only (2026-11-05)

Начало: NP-06 clean HEAD `224e8ca`, ветка
`lab/np07-resource-release-proof-20261105`.
SPEC и независимый P01–P36 oracle до реализации `85623e9`.
Модель и тесты `76c220f`. Host P01–P31 + R37–R43 PASS;
ASan/UBSan + Clang static analyzer + `nm -u` PASS,
3 повторных host-прогона PASS. 4 pthread producers по
4000 callback попыток и отдельно 30000 guard enter/leave;
R43 — контролируемый overlap STOP и удерживаемого callback.
3 негативных мутации close/cleanup/drain проверок обнаружены.
Отдельный ESP-IDF v5.5.6 `idf.py build size` PASS (exit 0),
реальные Xtensa `release_proof.c.obj` и
`sdk_event_release.c.obj` скомпилированы, inert `app_main`.
Unit NP-01..NP-07 PASS; TGCM 212 OK;
S3 Autopilot 30/30 PASS (exit 0), отчёт ignored
`build/s3-autopilot/report-20261105T211144Z-79157.json`.
Неизменённая S3 `idf.py reconfigure build size` PASS,
size tool 204601 байт, DIRAM 59843; NP-07 НЕ подключён.
Isolated size tool 191433 байт, DIRAM 56371 — не оценка
реальных runtime ресурсов NP-07.
Настоящие socket/TLS resources, task join, event-loop
quiescence, Wi-Fi stop/admission, HIL/Flash/eFuse/NVS/OTA
и Dahua/Telegram НЕ проверялись.
PRODUCTION BLOCKED.
[Подробный отчёт](docs/NP07_RESOURCE_RELEASE_PROOF_VERIFICATION_20261105.md).


## NP-08 — owned custom event loop + producer STOP quiescence (2026-11-05)

Стартовая чистая NP-07 `f9ad286`; ветка
`lab/np08-private-loop-quiescence-20261105`.
ТЗ и L01–L39 oracle до кода: `4e56bac`; исходники:
`e80f1c5`; review-fix: `cf7f832`. После фикса SDK
ошибка send публикуется до освобождения последнего producer lease.
Host L01–L34 + review R40–R44 PASS, ASan/UBSan/Clang
и static symbol audit PASS; три повтора финального host-runner PASS.
4 pthread × 8000 lease попыток при STOP, контролируемое
перекрытие SDK post, callback self-stop, owner delete fault
и stale ticket проверены на Mac mock. Три временных source
мутации (STOP/lease/dispatch guards) обнаружены исходными тестами.
Изолированный ESP-IDF 5.5.6 Xtensa `idf.py reconfigure build size`
PASS, exit 0; реальные `loop_owner.c.obj`,
`sdk_owned_loop.c.obj` подтверждены, `app_main` inert.
Изолированный size tool 191433 bytes, DIRAM 56371 —
НЕ runtime ресурсный замер NP-08 из-за возможного dead-strip.
NP-01..08 PASS, TGCM 212 tests OK,
S3 Autopilot 30/30 PASS, exit 0, ignored report:
`build/s3-autopilot/report-20261105T214111Z-89988.json`.
Основная S3 `idf.py reconfigure build size` PASS, exit 0,
size tool 204601 bytes/DIRAM 59843; NP-08 НЕ подключён.
Физическая S3, реальный esp_event callback/FreeRTOS task,
TCP/TLS resources, Wi-Fi admission, OTA/Flash/eFuse
не затрагивались. HIL NOT RUN; PRODUCTION BLOCKED.
[Отчёт](docs/NP08_PRIVATE_LOOP_QUIESCENCE_VERIFICATION_20261105.md).


## NP-09 — synthetic HIL preflight, actual HIL not authorized (2026-11-06)

База NP-08 clean HEAD `427daa2`;
ветка `lab/np09-hil-preflight-20261106`.
SPEC/oracle/HIL plan до кода `4f94805`;
C synthetic candidate, serial schema validator, C host SDK mock
`5a98a3c`; generated alternate build ignore `f51123c`.
Host 24 unittest PASS; 4 mutations schema detection PASS;
C `np09_hil_run()` на host SDK mock выдаёт корректный
транскрипт (parser: `TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)`);
8 негативных SDK modes и 1 bad metric отвергнуты.
ASan/UBSan, Clang analyzer и запрещённые API audit PASS.
ESP-IDF v5.5.6 default `AUTORUN=n` compile/link PASS
(`idf.py size` 191433 B, DIRAM 56371);
отдельный opt-in `AUTORUN=y` compile/link PASS
(201921 B; `xtensa-esp32s3-elf-nm` подтвердил
символ `np09_hil_run` в ELF). Оба образа НЕ прошивались;
Flash config изолированной цели 2MB — не рабочая N16R8.
NP01..NP08 host regressions PASS; TGCM 212 tests OK;
S3 Autopilot 30/30 PASS, exit 0 (ignored report:
`build/s3-autopilot/report-20261105T222456Z-6698.json`).
Неизменённая S3 diagnostic build PASS, size tool
204601 B, DIRAM 59843. H01–H13 NOT RUN,
реальной serial/heap/stack/FreeRTOS quiescence нет.

Предварительные failures: парсер требовал 11, а не
10 фреймов — исправлен без изменения frozen oracle;
первый mutation runner неверно ссылался на тест —
исправлен test-target; S3 Autopilot первый раз
отказался из-за dirty Git, повторён после commit
без `--allow-dirty`. Отдельный ночной runner
`tools/nightly_regression.py` сохранён независимым
коммитом `0677944` и не относится к NP-09 реализации.

**HIL NOT RUN; PRODUCTION BLOCKED.**
[Отчёт](docs/NP09_HIL_PREFLIGHT_VERIFICATION_20261106.md).

## NP-09 — H01/H02 physical S3 HIL, successful factory restore (2026-11-07)

Владелец разрешил действия с платой. На Mac проверены lab S3 rev v0.2,
16MB Flash, SB/FE OFF, diagnostic UART ESP-IDF v5.5.6. Снята приватная
предтестовая копия 0x0..0x10ffff (1114112 байт), partition parser ESP-IDF
PASS, SHA factory app 1MiB совпал с историческим T201H. Собрана
отдельная **16MB AUTORUN=y** NP09 HIL прошивка (202032 байта, SHA-256
6d3fe38c97996710166993bde24ec899ad593e6e35fdf1e8a33b0b1f5fd47dde).
App-only write+verify по 0x10000 PASS, настоящий serial H02:
NP09 10/10 ожидаемых событий, hits=1, callback_owner=1,
stop/retire PASS; host parser SCHEMA_OK (**не hardware attestation**).
Сразу после теста original factory app 1MiB восстановлен
write+verify PASS, UART вновь показал S3 memory diagnostic;
bootloader/partition/NVS/PHY 64KiB bytewise equal preflash.
H01/H02 PASS, H03 не испытан late-producer injection,
H04–H11 NOT RUN, H13 real HTTP/TLS OUT OF SCOPE.
Ни eFuse writes, ни OTA, ни Dahua/Telegram, ни network не выполнялись.
PRODUCTION BLOCKED. Отчёт:
[NP09 physical HIL](docs/NP09_HIL_DEVICE_VERIFICATION_20261107.md).

## NP-09/H03 — bounded late FreeRTOS producer on device (2026-11-07)

Ветка `lab/np09-h03-late-producer-20261107`, frozen independent oracle
`31840e1`, реализация/host тесты `8c486a0`. Новый эксперимент
`experiments/np09/h03_probe.c` и режим `CONFIG_NP09_H03_AUTORUN`
выключен по умолчанию. `firmware/esp32s3/` не менялась.

H03 host: 19/19 parser tests, 13 fault injection, 5 log mutations,
ASan/UBSan/Clang PASS; legacy NP09 H02 host PASS; NP01–NP08 host
PASS, TGCM 212/212 PASS, S3 Autopilot offline 30/30 PASS
(report `build/s3-autopilot/report-20261107T132221Z-6122.json`).
ESP-IDF 5.5.6 dedicated 16MB H03 `AUTORUN=y` build PASS:
app.bin 202320 bytes; default `H03=n, H02=n` BUILD PASS.

С разрешения владельца: fresh private 0x0..0x110000 backup совпал с
прошлой H02 копией; физическая S3 rev v0.2/16MB/SB+FE OFF подтверждена.
H03 app-only write+verify на 0x10000 PASS; отдельная real FreeRTOS producer
до STOP ожидала разрешения, post после STOP и после RETIRE дважды
получил `NP08_BLOCKED`, callbacks=1, 10/10 log frames, END pass.
Тот же исходный factory app 1MiB восстановлен write+verify PASS,
bootloader/partition/NVS 65536 bytes bytewise unchanged, UART снова
запустил memory diagnostic. H03 — только **ограниченный** HIL,
нет доказательства завершения чужих callbacks/real TCP/TLS или
task join. H04–H11 NOT RUN; PRODUCTION BLOCKED.

[Подробный H03-отчёт](docs/NP09_H03_LATE_PRODUCER_VERIFICATION_20261107.md).

## NP-09/H04 — bounded 4-producer SMP HIL after verified SDK fixes (2026-11-07)

Лабораторная ветка `lab/np09-h04-smp-producers-20261107`; HEAD на
начало повторной проверки `a201ad8`, tree clean. H04 был уже
частично реализован и трижды аппаратно **FAIL**: wave ACK, SDK
mutex contention, неверное предположение о
`esp_event_loop_run(...,0)`. Замороженные oracle в коммитах
`76d305e`, `3c399a8`, `2cef9a1`, `d9e5e2f`;
исправлены bounded SDK post и диспетчеризация одного события
за вызов SDK.

Свежие host tests H04 20 schema + 31 pthread + 14 negative
ASan/UBSan/Clang PASS; legacy H02/H03/NP08 PASS,
NP01–NP08 8/8 PASS, TGCM 212/212 PASS. S3 Autopilot offline 30/30 PASS. ESP-IDF 5.5.6
новый isolated 16MB H04 AUTORUN=y образ 202992 байт,
SHA256 605c9b75d3bdefaae525fe76890db254052410712efec01961400c4096e480a0,
BUILD PASS; default H02/H03/H04 autorun=n BUILD PASS.

Свежая приватная копия реальной S3 rev v0.2, 16 MB SB/FE OFF
`0x0..0x110000` **1114112 bytes bytewise equal** pre-H03.
H04 app-only write+verify PASS, device serial 15/15 frames:
4 producers, 2 cores, 8 waves, 32 accepted/callbacks,
4 BLOCKED after STOP, leases=0, retire success.
**H04 BOUNDED HIL PASS** впервые после трёх прежних FAIL.
Rollback исходного factory app 1MiB write+verify PASS,
nonapp 65536B bytewise equal; UART memory diagnostic PASS.
H05–H11 NOT RUN, real TCP/TLS H13 BLOCKED, production BLOCKED.
[Подробный отчёт](docs/NP09_H04_DEVICE_VERIFICATION_20261107.md).

## NP-09/H05 — held SDK lease race, host verification (2026-11-07)

Ветка `lab/np09-h05-held-sdk-20261107`, frozen independent H05
oracle `b4a4610`, отдельный race oracle `79884cb`
до исправления, код/test `07e3bec`. Найдена и
**воспроизведена на pthread SDK fake** гонка в
`np08_owner_can_unregister`: чтение STOPPED до
конкурентного SDK FAILED, затем zero leases давало
ошибочный допуск **SDK unregister**. Instrumented temp
source old **FAIL**, patched final acquire phase reread
**PASS**, SDK unregister/delete 0/0.

H05 host: 11 pthread schedules, success/error/timeout/
missing SDK witness, 2 negative source mutations,
ASan/UBSan/Clang **PASS**. NP-01..08 8/8 PASS,
NP09 H02/H03/H04 PASS, TGCM 212/212 PASS,
S3 Autopilot offline 30/30 PASS
(`build/s3-autopilot/report-20261107T162409Z-43420.json`).
ESP-IDF 5.5.6 NP09 default + H04 optin + S3 diagnostic
`idf.py build size` PASS. Оригинальные H04
device данные не переинтерпретированы.

## NP-09/H05 — независимый аудит и статус по измерениям (2026-11-08)

Заменяет предыдущую запись «H05 HIL PASS», которая объединяла разные
по силе доказательства и содержала ошибки (см. ниже). Подробно:
[отчёт аудита](docs/NP09_H05_INDEPENDENT_AUDIT_20261108.md),
[oracle SDK witness](docs/NP09_H05_REAL_SDK_WITNESS_ORACLE.md),
[oracle валидатора](docs/NP09_H05_VALIDATOR_ORACLE_20261108.md).
Ветка аудита `lab/np09-h05-independent-audit-20261108`; на плате в
рамках аудита никаких операций не выполнялось.

| Измерение | Статус | Основание |
| --- | --- | --- |
| SDK witness: сборка и ELF | PASS | `diff -ru` с SDK v5.5.6: один блок (7 строк); `call8` на хук по `0x42013d58` внутри `esp_event_post_to` (`0x42013ce8`); пересобранный из Git ELF совпал с прошитым по `.iram0.text`, `.flash.text`, `.flash.rodata`, `.dram0.data`; default-ELF без символов H05 |
| Сборка из чистого `git archive` | PASS | tracked-файлы HEAD без `sdkconfig.rename` |
| H05 host | PASS | `run_h05.sh`: 11 pthread-прогонов, 2 мутации, гонка, ASan/UBSan, Clang analyzer |
| Валидатор журнала (форма) | PASS | 234 случая, 0 отклонений; прежний валидатор принимает 163 из 234; 7 мутантов убиты. Происхождение журнала `NOT_ESTABLISHED` |
| Физический запуск | BOUNDED HIL PASS | один прогон, одна плата, success-путь; журнал воспроизведён из вывода терминала, вставленного владельцем; сырой захват порта в файл не сохранялся |
| SDK success-path (HIL) | BOUNDED HIL PASS | `sdk_entered`, lease=1 при STOP, teardown `WAIT` ×6, post после STOP `BLOCKED`, после релиза lease=0, `RETIRED`. Хук стоит до mutex/queue SDK |
| SDK unregister/delete = 0/0 при удержании (W07) | NOT VERIFIED (HIL) | на железе счётчики не вводились; «0/0» следует из того, что `teardown` вернул `WAIT` до обращения к SDK. Подсчёт есть только в host-фейке |
| Error-путь (W12, QUARANTINED) | HOST PASS; HIL NOT RUN | в зонде нет инъекции ошибки SDK |
| Timeout хука (W14) | HOST PASS (модель); HIL NOT RUN | |
| Доставка callback | NOT RUN | `dispatch` вернул `BLOCKED`, `hits=0`: событие осталось в очереди и сброшено `esp_event_loop_delete` |
| Restore приложения | PASS (побайтно) | read-only readback 2026-11-08: область `0x10000..0xFFFFF` равна `pre-h05`; загрузка даёт `e352dea` |
| Restore загрузчика и разметки | PASS (побайтно) | readback `0x0..0xFFFFF` (с разрешения владельца, `esptool read_flash --no-stub`): загрузчик, таблица разделов, NVS, `phy_init`, приложение — `ALL_REGIONS_MATCH`, SHA-256 файла = `178f4234…` (как у `pre-h05`). Не покрыто: `0x100000..0x10FFFF` и остальная Flash (H05 их не писал) |
| Production | BLOCKED | |

Исправленные ошибки прежней записи:
- «unregister/delete: 0/0 при занятом lease» — не измерялось на железе
  (строка `END` печатает `sdk_entered=1`, `leases_at_stop=1`,
  `teardown_wait=6` литералами; значимы только промежуточные события).
- «UART-лог сохранён локально» — неверно: сырой захват не сохранялся.
- В запись попали MAC и USB-идентификатор платы; удалены (в локальной
  истории коммита `420984e` они остаются, история не переписывалась).
- «Factory restore подтверждён» на момент записи опирался только на
  загрузку `e352dea`; побайтно подтверждён позже read-only readback
  (см. таблицу). Фактическая команда restore: `write_flash` образа
  1 MiB (`0x0..0x100000`) с `0x0`; скрипты были временными и удалены.

Flash в H05 (по выводу esptool): стёрты/записаны `0x0..0x4FFF`
(загрузчик, сборка H05, хеш `8dcf5d75…` ≠ прежний `b1035e33…`),
`0x8000..0x8FFF` (таблица разделов, содержимое идентично прежнему),
`0x10000..0x41FFF` (приложение). Это отступление от app-only протокола
H01–H04. Бэкап `pre-h05` (1 MiB, SHA-256 `178f4234…`) побайтно совпадает
по загрузчику, таблице разделов, NVS и области приложения с
preflash-снимками всех шести предыдущих прогонов; в нём приложение
`e352dea` (дескриптор образа). Readback выполнен 2026-11-08 (`experiments/np09/tests/compare_flash_regions.py`,
раздел 7.1 отчёта аудита): `ALL_REGIONS_MATCH`.

Регрессии аудита (фактически выполнены): NP-01…NP-08 8/8 PASS;
NP-09 H02/H03/H04/H05 host PASS; S3 Autopilot — первый прогон FAIL (1 TIMEOUT `run_t202_readonly_probe.sh` под нагрузкой параллельной сборки), повторный на свободной машине 31/31 PASS (HIL NOT_RUN); сборки default, лаборатория и лаборатория из чистого архива PASS.


## T-202 — preflight первого read-only чтения Dahua (2026-11-08)

Ветка `lab/t202-real-dahua-preflight-20261108`; oracle `1904856`/`3dc6dec`, код `d930c44`.

| Измерение | Статус | Основание |
| --- | --- | --- |
| RPC2-движок, oracle R01–R22 | PASS (host) | `run_t202_oracle.sh`, ASan/UBSan, analyzer, 5/5 мутантов |
| Mac CLI + реальный TLS на loopback mock, M01–M19 | PASS (host) | `run_t202_probe_mock_https.sh`, 3/3 мутантов |
| S3 Autopilot + ESP-IDF v5.5.6 build | PASS 33/33 | `tools/s3_autopilot.py --mode offline --allow-dirty`, отчёт в `build/s3-autopilot/` (вне Git) |
| Контакт с настоящим Dahua | NOT RUN | ни одного пакета к регистратору |
| Модель / firmware / HTTPS / сертификат | NOT VERIFIED | требуется L01 (владелец, экран регистратора) |
| Read-only авторизация на устройстве | BLOCKED | нужны HTTPS, учётная запись минимальных прав, разрешение |
| Маршрут Mac → регистратор | NOT VERIFIED | `en0` один RFC1918 /24; Tailscale: subnet routes не объявлены |
| ESP32-S3 ↔ Dahua, Dahua → Telegram | NOT RUN | код не подключён к `app_main` |
| Production | BLOCKED | — |

Исправлено: граница вложенности JSON до cJSON (риск стека ESP32), затирание
дерева cJSON со списком пользователей, наблюдаемый исход logout, классы ошибок
транспорта, режим `--tls-check` без credentials.
[Отчёт](docs/T202_DAHUA_REAL_READONLY_PREFLIGHT.md).

## T-202 — обнаружение портов лабораторного XVR (2026-11-08)

- По поручению владельца: TCP connect к 6 стандартным портам Dahua и один
  `HEAD /` без учётных данных. Учётные данные не передавались, настройки
  регистратора не менялись, адрес в Git не записан.
- Факт: 80 (HTTP), 37777 (двоичный протокол Dahua), 554 (RTSP) открыты;
  443/8443/8080/8088 закрыты. Владелец: пункта HTTPS в веб-интерфейсе нет.
  Противоречие: внешние заметки 04..06.11 фиксируют рабочий HTTPS 443 и
  HTTP 8088 → HTTPS на этом адресе. Статус HTTPS — INCONCLUSIVE (§11.1).
  Владелец подтвердил: сетевые настройки регистратора после 06.11 меняли.
  Следующий шаг — владелец снова включает HTTPS; затем L02 по разрешению.
- L02 `--tls-check` BLOCKED (порт закрыт), L03 BLOCKED на XVR5104C-S2.
  Нужен выбор: изолированный стенд с HTTP (новый ADR) или NVR2216-I.
  Подробности: `docs/T202_DAHUA_REAL_READONLY_PREFLIGHT.md` §11.
