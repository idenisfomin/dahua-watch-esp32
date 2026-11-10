# S3-SEC-ROM-A1 — ROM/HIL план, 2026-11-05
**НЕ ВЫПОЛНЯЛСЯ. Требует отдельного разрешения на device-affecting операции.**
Связанное ТЗ: [SPEC](S3_SECURITY_ROM_AUDIT_SPEC_20261105.md).
Базовый commit7fb1182; installed project esptool/espefuse5.6.0.

## 1. Что допустимо сейчас
Только USB metadata/lsof, чтение исходников/документов/CLI help/version,
checksum существующего backup. Эти действия не требуют serial open.
Любая реальная команда ниже требует открыть порт и общаться с ROM.
Команды read-only по Flash/eFuse, но НЕ по всему состоянию устройства.

## 2. Точная граница разрешения R1
Перед R1 повторить metadata/lsof и подтвердить у владельца роль платы:
spare/допустимая остановка диагностической прошивки. Не выводить из
старого UART, что на ней гарантированно нет новой рабочей программы.
Согласовать:
1. Перевод конкретной платы в ROM: один контролируемый BOOT/EN reset
   оператором после проверки кнопок/схемы. GPIO0 low на reset,
   GPIO46 должен быть low/floating по документации S3. Сейчас не трогать.
2. Два последовательных serial open/sync/read/close для двух команд.
   Заданные no-reset не исключают driver/open-induced reset.
3. Volatile register effects штатного connect: S3 tool _post_connect
   может disable RTC WDT/enable SWD autofeed при native USB Serial/JTAG.
   Это не eFuse/Flash write, но всё равно state change.
4. После чтения один разрешённый normal reset с отпущенным BOOT для
   выхода из ROM. Без него --after no-reset оставит приложение остановленным.
5. Никаких дополнительных automatic reset strategies/fallback/retries,
   Flash/NVS/eFuse writes, stub upload, чтения Flash или значений ключей.

На Mac наблюдается USB bridge с VID1A86/PID55D3 и port usbmodem;
их принадлежность одному SoC не доказана только metadata. Native USB
Serial/JTAG доступность и on-chip disable bits не подтверждены.
Способ entry/exit нельзя выбрать только по названию /dev/cu.usbmodem.

## 3. Подготовленные команды: только ПОСЛЕ R1
Не запускать эти блоки в текущем аудите. Exact v5.6.0 environment,
115200, explicit ESP32-S3; generic PATH/esptool.py не использовать.
PORT обязательно перепроверить перед разрешённым сеансом.

### R1a — ROM security report
После согласованного ручного входа в ROM:
```sh
/Users/getapp/Projects/dahua-watch-esp32/.venv311/bin/python -m esptool \
  --chip esp32s3 --port /dev/cu.USB_SERIAL_REDACTED --baud 115200 \
  --before no-reset --after no-reset --no-stub --connect-attempts 1 \
  get-security-info
```
Одна connect attempt может содержать до5 sync packets по исходнику.
Это чтение flags/key purposes/crypt count, не values ключей.
Числовой Chip ID в security report — ROM SoC ID, не подтверждение
уникальной идентичности экземпляра. Startup output может содержать MAC;
сохранять только разрешённую redacted сводку, не raw transcript.
Не использовать --trace/--verbose или debug. При тайм-ауте/неизвестном
режиме остановиться; не добавлять usb-reset/default-reset автоматически.

### R1b — выборочная eFuse-сводка, без key values
Только если R1a показал доступность обычного ROM и владелец разрешил R1b:
```sh
/Users/getapp/Projects/dahua-watch-esp32/.venv311/bin/python -m espefuse \
  --chip esp32s3 --port /dev/cu.USB_SERIAL_REDACTED --baud 115200 \
  --before no-reset --after no-reset \
  summary --format json \
  WR_DIS RD_DIS SECURE_BOOT_EN SECURE_BOOT_AGGRESSIVE_REVOKE SECURE_BOOT_KEY_REVOKE0 SECURE_BOOT_KEY_REVOKE1 SECURE_BOOT_KEY_REVOKE2 SPI_BOOT_CRYPT_CNT DIS_DOWNLOAD_MANUAL_ENCRYPT DIS_DOWNLOAD_ICACHE DIS_DOWNLOAD_DCACHE DIS_DOWNLOAD_MODE ENABLE_SECURITY_DOWNLOAD DIS_USB_SERIAL_JTAG DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE DIS_USB_OTG DIS_USB_OTG_DOWNLOAD_MODE DIS_USB_JTAG DIS_PAD_JTAG SOFT_DIS_JTAG STRAP_JTAG_SEL SECURE_VERSION KEY_PURPOSE_0 KEY_PURPOSE_1 KEY_PURPOSE_2 KEY_PURPOSE_3 KEY_PURPOSE_4 KEY_PURPOSE_5
```
Синтаксис/28 полей проверены ТОЛЬКО --virt, без порта. Это не eFuse result.
--no-stub не является espefuse option; штатный get_esp не загружает
новый stub, но способен использовать уже присутствующий. Поэтому
предварительно нужен подтверждённый ROM, а не оставленный flasher stub.
espefuse не имеет CLI --connect-attempts: штатный connect имеет свой
bounded retry; external supervisor ограничить20s, не перезапускать команду.
После timeout состояние считается UNKNOWN; normal reset отдельно по R1.
При Secure Download Mode register reads могут быть запрещены:
R1b тогда BLOCKED, не обходить ограничение.
Нельзя заменять selective summary на summary без списка или dump.
Нельзя добавлять BLOCK_KEY0..5, MAC/user data или --debug.
espefuse может прочитать другие eFuse в RAM при initialization, но печатать/
сохранять разрешено только эти28 non-secret metadata fields.

### R1c — возврат приложения
Ручной normal reset оператором после освобождения BOOT, в рамках явного R1.
Не выполнять esptool run/hard-reset либо повторно открывать monitor
без согласования. Наблюдение загрузки требует отдельного согласованного
UART окна или заранее утверждённой индикации; «reset выполнен» не равно
«приложение работает». При неуспехе не перепрошивать автоматически.

## 4. Как интерпретировать результаты
- SECURE_BOOT_EN + purposes SECURE_BOOT_DIGEST0..2 + revoke flags:
  конфигурация доверия, но не тест отказа неподписанного образа.
- SPI_BOOT_CRYPT_CNT: нечётный popcount => FE enabled; это НЕ SPI flash
  DIO/QIO mode и НЕ само по себе RELEASE.
- Для S3 SDK5.5.6 release классификация: FE enabled; crypt count
  write-protected (WR_DIS bit4) либо saturated7; DIS_DOWNLOAD_MANUAL_ENCRYPT,
  DIS_DOWNLOAD_ICACHE и DIS_DOWNLOAD_DCACHE выставлены.
  Затем отдельно проверить key purpose/locks и download/JTAG restrictions.
- RD_DIS bits0..5 — read protection KEY0..5; WR_DIS bits23..28 — block
  write locks; bits8..13 — purpose locks; bit0 — lock самого RD_DIS.
  Карта взята из exact SDK components/efuse/esp32s3/esp_efuse_table.csv.
- HMAC_UP purpose8 + locks — кандидат на NVS key, не доказательство
  реально используемого ключа/валидного encrypted NVS.
  USER/unused purpose не доказывает, что блок пуст: contents не читаем.
  Ни один slot не выделять для burn по этой сводке.
- SECURE_VERSION — anti-rollback metadata для firmware, не монотонный
  счётчик Telegram cursor или config generation. S3 поле16 bits конечно.
- USB/JTAG/download fuses показывают policy, не гарантируют рабочий
  recovery path. USB-UART bridge может оставаться видимым при недоступном ROM.
- NVS Encryption нельзя подтвердить одной ROM summary: нужен approved
  HIL actual partition/init/key/readback с synthetic secrets.

## 5. Восстановление и irreversible gates R2/R3 — НЕ часть R1
До любых security changes:
- отдельная запасная S3, verified pinout/power/USB, exact image hashes и
  полный перечень offsets/erase ranges;
- новый отдельно разрешённый backup; имеющийся старый16MiB dump не
  свидетельствует о текущем Flash и не проверен восстановлением;
- на spare отдельно разрешённая проверка восстановления совместимого образа;
- утверждённый factory manifest с распределением6 key blocks: FE XTS128
  занимает1, XTS256 —2; NVS HMAC1, enrollment HMAC1, SB digests1..3.
  Сочетание XTS256 +2 HMAC +3 digests требует7 и не помещается в6.
  План ротации ключей выбрать ДО burn, не сокращать защиты произвольно;
- FE/HMAC secrets read/write-protected; Secure Boot PUBLIC digest должен
  оставаться READABLE, иначе boot может отказать;
- защищённые FE/HMAC keys provision/read-protect ДО SB default RD_DIS lock.
  Не включать ALLOW_EFUSE_RD_DIS как обход без отдельного анализа;
- не использовать nvs_flash_init как диагностический probe: в HMAC схеме
  SDK может автоматически сгенерировать/записать отсутствующий eFuse key;
- signed recovery/OTA A/B и self-test rollback сначала на spare.
  Текущий single factory layout не даёт OTA A/B.
  SB/FE/SECURE_VERSION/revoke/download locks могут навсегда исключить
  старый plaintext backup/старую подписанную версию/ROM recovery;
- signing keys в offline custody, пер-device encryption/HMAC keys,
  recovery assets отдельно от Git. Без схемы возврата — STOP.

R2: только отдельное разрешение на диапазоны Flash/NVS, тестовые образы,
power-cut/corruption, restore и reset.
R3: отдельное irreversible разрешение на каждый eFuse field/key block,
purpose/read/write lock, SB/FE/antirollback/download/JTAG policy.
Текущий аудит не генерирует такие ключи и не даёт разрешения R2/R3.

## 6. Spare-board acceptance
SB: корректная подпись boot, неверная/повреждённая подпись rejected.
FE: offline ciphertext readout не содержит synthetic marker; образ не
запускается на другом экземпляре с другим ключом; invasive protection
не объявлять абсолютной.
NVS: existing correct HMAC keys init/readback, wrong/missing key fail;
отсутствие plaintext token, отсутствие auto-key generation.
Rollback: старая firmware security version rejected, valid OTA failure
возвращается к разрешённому образу. Config rollback отдельно по trusted floor.
Power-cut: owner/cursor/pause границы => complete или BLOCKED, без false ACK.
Owner: physical verifier + fresh entropy + replay/rate limits + exact IDs.
Все mutation/power operations требуют R2/R3; Telegram/Dahua не участвуют.
