# S3-SEC-ROM-R1 — разрешённые ROM чтения
Дата2026-11-05 Europe/Kyiv. Base368e950. Ветка audit/s3-rom-security-read-20261105.
Пользователь явно подтвердил предложенный R1: остановка прошивки,
ROM/reset, два serial-сеанса, штатные volatile effects и normal-reset exit.
Это НЕ разрешение на R2/R3 provisioning/Flash/NVS/eFuse writes.

## Выполнение
До начала Git clean, порт существует, lsof обоих cu/tty не обнаружил
holders (exit1, пустые stdout/stderr).
Выбран explicit project .venv311/bin/python, esptool/espefuse5.6.0.
Вместо ручного BOOT/EN использован согласованный controlled reset
через штатный default-reset. Physical buttons/GPIO не трогали.

R1a: esptool --chip esp32s3 --port /dev/cu.USB_SERIAL_REDACTED
--baud115200 --before default-reset --after no-reset --no-stub
--connect-attempts1 get-security-info.
Завершение2026-11-05T03:28:51.240077UTC (05:28:51 Kyiv), exit0,
stderr пуст. Фактические CLI аргументы --baud 115200 и --connect-attempts 1.
Одна connect attempt, без повторного запуска команды, timeout20s.
Фильтр вывел только security flags/key PURPOSES/SoC ID, без raw UART.
Flags0x00000000, chip ID9 (тип SoC, не уникальная identity), API version0.
Secure Boot Disabled; Flash Encryption Disabled; SPI_BOOT_CRYPT_CNT0x0.
BLOCK_KEY0..5 USER/EMPTY по названию purpose, не по чтению содержимого.

R1b: espefuse --chip esp32s3 --port тот же --baud 115200
--before no-reset --after hard-reset summary --format json
с ровно28 полями из S3_SECURITY_ROM_DIAGNOSTIC_PLAN_20261105.md.
Завершение03:29:10.035276UTC (05:29:10 Kyiv), exit0, stderr пуст.
JSON keys точно совпали с allowlist; вывод только value/readable/writeable.
Все28 полей readable=true/writeable=true. Raw key blocks не выводились.
Инструмент подтвердил Hard resetting. Контролируемый выход выполнен
через --after hard-reset в конце второго сеанса, без третьего открытия.
После сеанса device node существует; это НЕ подтверждение загрузки app.
Штатный connect может менять volatile watchdog registers в зависимости
от transport; факт конкретных таких записей отдельно не трассировали.

## Фактическая security-сводка
| Поля | Полученное |
|---|---|
| WR_DIS, RD_DIS | 0, 0 |
| SECURE_BOOT_EN, SECURE_BOOT_AGGRESSIVE_REVOKE | false |
| SECURE_BOOT_KEY_REVOKE0/1/2 | false |
| SPI_BOOT_CRYPT_CNT | 0x0 ROM, Disable eFuse summary |
| DIS_DOWNLOAD_MANUAL_ENCRYPT, DIS_DOWNLOAD_ICACHE/DCACHE | false |
| DIS_DOWNLOAD_MODE, ENABLE_SECURITY_DOWNLOAD | false |
| DIS_USB_SERIAL_JTAG, DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE | false |
| DIS_USB_OTG, DIS_USB_OTG_DOWNLOAD_MODE | false |
| DIS_USB_JTAG, DIS_PAD_JTAG | false |
| SOFT_DIS_JTAG, STRAP_JTAG_SEL | 0, false |
| SECURE_VERSION | 0 |
| KEY_PURPOSE_0..5 | USER |

## Выводы
SB и FE действительно OFF на момент чтения, не только в sdkconfig.
FE не находится ни в Release, ни в Development: она DISABLED.
HMAC_UP/Flash/SB-digest назначения в KEY0..5 не установлены.
USER purpose не является доказательством пустого блока: contents намеренно
не выводились, нельзя считать slots готовыми к безопасной записи.
RD_DIS/WR_DIS0 означают отсутствие этих eFuse read/write locks.
Обычный ROM доступен через проверенный serial path. Native USB/JTAG
функциональность не проверена; false disable bits не равны interface HIL.
Защищённый Telegram store TGCM4 не может пройти требуемый hardware gate.
Саму NVS, её разметку/содержимое не читали и не изменяли.
Firmware anti-rollback защиты этим значением0 не доказано; sdkconfig
по-прежнему без соответствующего production workflow.

## Статусы и запреты
ROM metadata read PASS. Controlled exit reset command PASS.
Post-reset application boot/health NOT VERIFIED — новый UART не открывали.
Full PSRAM/TLS/Wi-Fi/Telegram/Dahua tests NOT RUN.
Не было stub upload, Flash/NVS/eFuse write/erase, key generation,
SB/FE enable, подписания/прошивки, Telegram/Dahua или auto-delete.
Только штатные serial/ROM control effects в рамках R1.
Raw transcripts и значения ключей не сохранены в Git.

## Следующий этап
Production BLOCKED. Сначала отдельный factory key-slot/rotation manifest,
recovery/OTA design и spare board; затем точное R2/R3 согласование
необратимых полей и Flash ranges. Общая фраза подтверждения R1 не
используется как разрешение прожигать eFuse.
Для фактического подтверждения возврата приложения нужен отдельно
согласованный UART capture (с риском ещё одного reset) или внешняя
проверенная индикация. Сейчас подтверждён только выполненный hard-reset.
