# NP-09/H04 — подтверждённый ограниченный SMP HIL после исправлений

Дата проверки: **2026-11-07**. Испытание на лабораторной
**ESP32-S3 rev v0.2**, Flash 16 МБ; SDK ESP-IDF v5.5.6
(`880a203ae603d08a94d06aa01e0d6761958e5e9e`).

**H04 BOUNDED HIL PASS** в одном реальном прогоне.
**H05–H11 NOT RUN; H13 real TCP/TLS BLOCKED; PRODUCTION BLOCKED.**

## 1. Git и объём разрешения

Ветка при проверке: `lab/np09-h04-smp-producers-20261107`;
HEAD перед запуском: `a201ad8`, дерево чистое.
H04 уже разрабатывался в отдельной ветке. Не дублировали
реализацию и не изменяли существующие исходники; проверен
зафиксированный код H04, SDK v5.5.6 и прежние испытания.
Ранее совершены коммиты с независимым oracle:
`76d305e`, `3c399a8`, `2cef9a1`, `d9e5e2f`.
Они предшествовали соответствующим исправлениям.

Владелец ранее явно разрешил действия с лабораторной платой.
В этом прогоне применены только **app-only**
`write_flash 0x10000`, `verify_flash`, read-only
`get_security_info`, `flash_id`, `read_flash` и
контролируемые reset при взаимодействии с ROM.
Не запускались `erase-flash`, eFuse write, NVS write,
OTA, Wi-Fi, Dahua, Telegram и операции с пользователями.
Рабочая `firmware/esp32s3` и production-конфигурация
не менялись. Приватные дампы/сырые логи находятся на Mac вне Git.

## 2. История ошибок — не переписывать как PASS

H04 ранее трижды запускался на устройстве с результатом FAIL:
1. `wave_ack status=fail` при конкурентных posts.
2. Диагностика показала NP08 results `5,2,2,5`,
   phase FAILED; причина SDK error на плате не была
   записана. Проверка установленного SDK показала
   `xSemaphoreTakeRecursive(loop->mutex, ticks_to_wait)`;
   прежний nonblocking `ticks=0` мог привести к timeout.
3. После bounded SDK wait аппаратная попытка отвергнута
   на `dispatch status=fail`; SDK `esp_event_loop_run(...,0)`
   обрабатывает максимум один элемент очереди.
   Прежний host mock неверно обрабатывал все четыре события.

В коммитах `333920f` и `a201ad8` исправлены:
новая ограниченная `np08_sdk_post_bounded` с lease через SDK
(старый `np08_sdk_post` остаётся nonblocking); четыре вызова
`np08_sdk_dispatch` с проверкой прироста callback ровно +1.
Это исправления конкретных моделей/ожиданий, **не общее
доказательство отсутствия races**.

## 3. Независимые host-проверки в текущем запуске

| Проверка | Результат |
| --- | --- |
| `sh experiments/np09/tests/run_h04.sh` | **PASS**: 20 unittest, 31 контролируемый pthread schedule, 14 негативных fault modes, ASan/UBSan и Clang Analyzer |
| `sh experiments/np08/tests/run.sh` | **PASS**: L01–L34, R40–R50, анализаторы |
| `sh experiments/np09/tests/run.sh` | **PASS**: legacy H02 |
| `sh experiments/np09/tests/run_h03.sh` | **PASS**: legacy H03 |
| `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212/212 PASS** |
| `python3 tools/s3_autopilot.py --mode offline --skip-build` | **30/30 PASS**, `report-20261107T145027Z-30162.json` |
| `sh experiments/np01..np08/tests/run.sh` по каждому | **8/8 PASS** |
| `idf.py -B build_h04_checked_16mb ... build size` | **PASS**, отдельная чистая сборка SDK ESP-IDF v5.5.6, H04=y, H02/H03=n |
| `xtensa-esp32s3-elf-nm` | Реально linked `app_main` и `np09_h04_run` |
| `idf.py -DIDF_TARGET=esp32s3 build size` in NP09 default | **PASS**, H02/H03/H04 AUTORUN=n; ELF содержит `app_main`, но не `np09_h04_run` |

Изолированный H04 bin: **202992 байта**,
`idf.py size`: **202877 байт**, DIRAM **74931 байт**.
SHA-256:
`605c9b75d3bdefaae525fe76890db254052410712efec01961400c4096e480a0`.
Разница размеров обусловлена инструментами и форматом образа,
не является RAM consumption.

## 4. H01 preflight перед аппаратным повтором

- `get_security_info` и `flash_id` read-only снова подтвердили
  ESP32-S3 rev v0.2, Flash **16 МБ**, Secure Boot Disabled
  и Flash Encryption Disabled.
- Свежая приватная копия Flash `0x0..0x10ffff`
  (**1114112 байт**) была снята **до** записи H04.
  Побайтово совпала с pre-H03 backup, factory app имеет
  SHA-256 `900b4254cb5947cad7727648f4fd8e63d1c73f062ad1fea214e053e72f19fc2f`.
- Буфер H04 под Flash 16 МБ, factory partition 1 МБ:
  app bin 202992 байта помещается.
- Таблица разделов сгенерированного build
  побайтово совпала с preflash partition (3072 байта).
  Проверено отсутствие посторонних держателей UART.
- Приватный одноразовый скрипт HIL получил
  правильный SHA-256 image и factory backup, проверил
  Git clean, ветку и флаги H04=y, H02/H03=n:
  `STRICT_PREFLIGHT_PASS`.
- Приватный backup и capture сохранены в
  `~/esp/device-backups/np09-h04-recheck-20261107/`
  (каталог 0700, бинарники 0600), не в Git.

## 5. Фактическое аппаратное испытание H04

1. Только тестовое приложение записано по `0x10000`:
   `HIL_FLASH_PASS`; отдельная `HIL_VERIFY_PASS`.
2. UART 115200 на настоящей лабораторной ESP32-S3
   получил **15/15 ожидаемых кадров** `NP09H04|`.
   Тест подтвердил READY четырёх producers, два ядра,
   восемь волн и cumulative
   `accepted=4,8,12,16,20,24,28,32`,
   `hits=4,8,12,16,20,24,28,32`,
   `rejected=0` до STOP.
3. `park status=ok`, `stop status=ok leases=0`,
   `late status=blocked count=4 hits=32`,
   `retire status=retired`,
   `END result=pass accepted=32 rejected=4 hits=32 cores=2`.
   Парсер `validate_h04.py` принял transcript:
   `TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)`.
   Парсер не удостоверяет устройство; происхождение
   установлено отдельно через ROM identity, image SHA и
   write/verify/UART.
4. Скрипт завершил `H04_SMP_BATCH_SEQUENCE_PASS`.
   Это **один ограниченный SMP schedule**, а не стресс-тест
   произвольных одновременных остановок.
5. Обязательный rollback: оригинальный factory app 1 МБ
   записан и `verify_flash` проверил все
   **1048576 байт** (`RESTORE_VERIFY_1M_PASS`).
   Одноразовый скрипт завершился exit 0.
6. Дополнительное физическое `read_flash 0x0 0x10000`:
   **65536 байт побайтово совпали** с pre-HIL snapshot,
   включая область загрузчика, partition table, NVS/PHY.
7. Пассивный UART после восстановления: обнаружены
   `Dahua Guard S3: PSRAM diagnostic` и ESP-IDF v5.5.6;
   H04-префикс больше не появлялся.
   Был признак ROM boot; открытие UART могло вызвать reset.

## 6. Security/code review и оставшиеся риски

- Самостоятельно проверены области: bounded wait, max 10 ticks
  **на каждый SDK stage**, лизинг до обращения к handle,
  один owner dispatch, STOP запрещает новые отправки,
  отказ SDK вызывает fail-closed. Никаких новых SDK
  TLS/HTTP вызовов в H04.
- В H04 ошибки задач/отправки сохраняют boot-lifetime
  статический контекст. Это предотвращает небезопасное
  освобождение, **но не доказывает FreeRTOS join**.
- Физически инструментирован счётчик callbacks (32)
  и запрет четырёх новых posts после STOP. Количество
  внутренних SDK вызовов post в device HIL **отдельно
  не подсчитывалось**; в host mock проверялось.
- Подлинной независимой внешней security review нет.
  Один H04 PASS не доказывает отсутствие всех inter-core
  data races, queue-overflow behavior, стабильность RAM,
  safe STOP при lease внутри SDK, callback in-flight,
  watchdog, real network/TCP/TLS или power-cut recovery.
- **H05–H11 NOT RUN, H13 BLOCKED**, основная
  прошивка Dahua Guard по-прежнему диагностическая,
  Secure Boot/Flash/NVS Encryption остаются неактивными.
  Production и auto-delete **BLOCKED**.

## 7. Итог

**H04 BOUNDED DEVICE PASS** на одной реальной плате и одном
контролируемом прогоне, после исправления двух ошибок
в модели SDK. **Восстановление factory app + сохранность
non-app region PASS**.

Дальше: H05 STOP во время удерживаемого SDK lease;
до кода — отдельный независимый oracle и критерий
отсутствия преждевременного unregister/delete.
Физические испытания H05 — отдельный gated этап.
