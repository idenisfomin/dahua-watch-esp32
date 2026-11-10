# NP-09/H03 — фактический HIL позднего producer после STOP/RETIRE

Дата: 2026-11-07. Платформа: лабораторная ESP32-S3 rev v0.2, 16MB Flash.
**H03 ограниченный HIL PASS; полный callback-quiescence / real TLS
NOT VERIFIED; PRODUCTION BLOCKED.**

## Исходный контракт и Git

- Рабочая ветка `lab/np09-h03-late-producer-20261107`;
  исходный чистый H02 HEAD `1be6ffc`.
- До изменения исходников независимый oracle H03 R34–R49:
  `docs/NP09_H03_LATE_PRODUCER_ORACLE_20261107.md`,
  commit `31840e1`.
- Код, инертный Kconfig, независимый parser, мок FreeRTOS/pthread,
  fault-injection и тесты: commit `8c486a0`.
- Затронуты только `experiments/np09/`, новые отчёты/проектный статус;
  `firmware/esp32s3/` не менялась.
- Физические операции выполнялись после явного разрешения владельца
  на лабораторную плату. Изменяли только область factory app `0x10000`;
  запись eFuse, `erase-flash`, NVS, bootloader, partition table, OTA,
  Wi-Fi, Dahua и Telegram **не выполнялись**.
  Для обмена с ROM/записи и восстановления были контролируемые reset.

## Что именно проверяет H03

- Owner исполняет один synthetic callback `esp_event`
  без dedicated event task, затем `np06_worker_park` и `np08_sdk_stop`.
- Отдельная реально созданная `xTaskCreateStatic` FreeRTOS producer
  task сигнализирует READY **до STOP**, но не вызывает post до
  явного разрешения owner.
- После STOP task делает `np08_sdk_post`; ожидается
  `NP08_BLOCKED` и `callback_hits=1`.
  Только после ACK и проверки release conditions вызывается
  `np08_sdk_teardown`, ожидается `NP08_RETIRED`.
- Затем та же task делает post после RETIRE:
  ожидается `NP08_BLOCKED`, `callback_hits=1`.
- Task остаётся навсегда заблокированной в конце успешного
  прогона на boot-lifetime статическом TCB/стеке;
  **нет task join или доказанного освобождения task resources**.
  При ошибках нет unsafe unregister/delete: контекст retained
  до reset/recovery.

## Host и реальный ESP-IDF SDK — фактические проверки

| Проверка | Результат |
| --- | --- |
| `sh experiments/np09/tests/run_h03.sh` | PASS: 19/19 Python schema tests, 5 log mutations, 13 negative modes task/SDK, настоящий H03 C под host pthread, ASan/UBSan, Clang Static Analyzer и запрещённые API audit |
| `sh experiments/np09/tests/run.sh` (legacy H02) | PASS: 24 Python cases, 4 mutations, C mock + negative fault injection |
| `sh experiments/np01..np08/tests/run.sh` (каждый) | Все 8 host runners PASS |
| `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212/212 PASS** |
| `idf.py -B build_h03_16mb -DSDKCONFIG=... -DSDKCONFIG_DEFAULTS=... -DIDF_TARGET=esp32s3 build size` | ESP-IDF v5.5.6 **PASS**, H03 autorun=y, H02=n, target esp32s3, 16MB Flash, static FreeRTOS allocation |
| `idf.py -DIDF_TARGET=esp32s3 build size` в NP09 default | PASS: оба NP09 autorun=n; `app_main` linked, H03 не linked в default ELF |

SDK commit:
`880a203ae603d08a94d06aa01e0d6761958e5e9e`.
H03 output `np09_hil_preflight.bin`: **202320 bytes**;
`idf.py size`: **202205 bytes**, DIRAM **61539 bytes**.
SHA-256:
`f7d60b40ef457d12dbb8205894b7ce858b9945af63645813be0e6ca97b37277c`.
`esptool image_info`: checksum и validation hash **valid**.
Оба байтовых значения размера — tool-specific, не runtime heap/stacks.

Host-mock инструментировал **один** вызов SDK
`esp_event_post_to` в успешной последовательности (исходная
разрешённая отправка): после STOP и RETIRE дополнительных
вызовов SDK в моках не было. На физической плате счётчик
внутренних вызовов SDK отдельно **не инструментировался**;
`NP08_BLOCKED` согласуется с исходным барьером и указанной моделью.

## H01 preflight перед повторной аппаратной записью

- `esptool.py v4.12.0` read-only `get_security_info` и
  `flash_id` подтвердили ESP32-S3 rev v0.2, 16MB Flash,
  Secure Boot и Flash Encryption **Disabled**.
- Считана свежая приватная копия `0x0..0x10ffff`:
  **1114112 bytes**, вне Git, права каталога 0700,
  бинарников 0600. Полное содержимое **побайтово совпало**
  с H02 preflash backup от 2026-11-07.
- Исходное приложение `0x10000..0x10ffff`
  SHA-256:
  `900b4254cb5947cad7727648f4fd8e63d1c73f062ad1fea214e053e72f19fc2f`
  (совпало с T201H и H02).
- H03 binary config: Flash=16MB, app size 202320 < factory
  1048576, partition table build **побайтово совпала**
  с прочитанной областью из Flash (3072 байта).
- Preflight локального однократного скрипта H03
  `run_np09_h03_once.py`: SHA, размеры, разметка, чистый Git,
  H03=y и H02=n — PASS. Скрипт и backup приватные, вне Git.

## Аппаратный запуск — измеренные факты

1. App-only запись H03 по `0x10000`: `esptool write_flash`
   **PASS**; отдельный `esptool verify_flash` **PASS**.
2. UART 115200 получил **10 из 10** NP09H03 записей, без
   MAC/SSID/account/token/паролей:
   - BEGIN, open, dispatch (hits=1), worker_ready,
     park, stop, late_stop **blocked**, retire **retired**,
     late_retire **blocked**, END **pass** (hits=1).
3. `validate_h03.py` вернул
   `TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)`.
   Это утверждает только структуру журнала. Физическое происхождение
   подтверждено независимо комбинацией ROM identity, image SHA,
   app-only write/verify и UART, но это не cryptographic attestation.
4. **H03 ограниченный HIL PASS**: настоящий поздний producer
   через public NP08 wrapper отклонён после STOP и после
   RETIRED в одном воспроизводимом запуске.
5. Немедленно восстановлен исходный factory app:
   `esptool write_flash 0x10000 <private-original-1MiB>`
   **PASS**, независимый `verify_flash` для **1048576 байт PASS**.
6. Отдельный физический `read_flash 0x0 0x10000`
   подтвердил **побайтовое совпадение 65536 байт**
   неизменяемой области bootloader/partition/NVS/PHY
   с preflash.
7. Пассивный UART после rollback: снова
   `Dahua Guard S3: PSRAM diagnostic` и ESP-IDF v5.5.6,
   около 4556 байт. Признак ROM boot при открытии;
   возможный reset от UART не исключён.

## Обнаруженные проблемы / самостоятельный review

- Первый C host link выдавал missing `np09_hil_run`, поскольку
  переиспользованный mock исходник H02 определял неиспользуемую
  legacy entrypoint. Исправлен набор тестовой линковки:
  добавлен реальный `hil_probe.c`, поведение H02 не меняли.
- Первая подготовка приватного H03 one-shot wrapper остановилась
  на неверной вспомогательной проверке имени локальной
  переменной шаблона. Исправлено **до аппаратной записи**;
  preflight повторно PASS без ослабления H03 oracle.
- Положительный результат не доказывает, что произвольный
  callback другого SDK producer после STOP отсутствует.
  Никакого concurrent STOP inside esp_event_post_to,
  multi-producer SMP collision, OOM, WDT, power cut или
  HTTP/TLS owner release не проверено.
- Owner task уведомления имеют ограниченный timeout 2000ms,
  но одиночный H03 PASS не устанавливает latency bounds
  под нагрузкой.
- Используется boot-lifetime static TCB/stack, без
  подтверждённого task exit/join; никаких runtime heap
  thresholds для H04/H09 не получено.
- Безопасность Dahua Guard для эксплуатации не улучшена
  включением H03, поскольку эксперимент не подключён
  к рабочей S3 прошивке. Аппаратные security функции
  Secure Boot/Flash/NVS Encryption не подтверждены активными.
- Review выполнен на коде/host/device evidence в рамках
  данного этапа; внешнего независимого security audit нет.
- `PRODUCTION BLOCKED`: FR-01 Wi-Fi recovery, real
  HTTP/TLS release, Telegram/Dahua end-to-end, rollback floor,
  durable storage, OTA остаются отдельно открытыми.

## Текущий статус и безопасное продолжение

**H03 bounded HIL PASS**, original factory restore/verify PASS.
**H04–H11 NOT RUN; H13 (real TCP/TLS) BLOCKED**.
Следующий этап H04 — несколько producers и 2 ядра:
сначала независимый oracle, bounded queue и ресурсы,
затем mock/SMP fault injection и отдельный HIL preflight
с безопасным app-only rollback. Нельзя считать H03
доказательством полной quiescence или разрешением auto-delete.
