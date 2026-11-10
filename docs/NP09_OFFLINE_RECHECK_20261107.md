# NP-09 — повторная offline-проверка готовности HIL preflight (2026-11-07)

**Статус:** HOST TESTS PASS; ESP-IDF DEFAULT/OPT-IN COMPILE+LINK PASS; HIL NOT RUN; PRODUCTION BLOCKED.

## Исходная точка и разрешённый объём

Проверено через Desktop Commander на Mac в `/Users/getapp/Projects/dahua-watch-esp32`.
Перед проверками ветка `lab/np09-hil-preflight-20261106`, HEAD `cf3cc3c`,
Git worktree чистый. Изучены `AGENTS.md`, проектные документы, frozen
`experiments/np09/SPEC.md` и `tests/ORACLE.md`, предыдущий
`docs/NP09_HIL_PREFLIGHT_VERIFICATION_20261106.md`, `hil_probe.c`,
`validate_transcript.py`, `tests/run.sh`, Kconfig, изолированный `app_main`.

Испытание **только на Mac**: никаких операций с физической ESP32-S3,
UART, reset, Wi-Fi, Dahua, Telegram, NVS/Flash/eFuse, OTA или пользовательскими
учётными записями. Этот отчёт не разрешает flashing. Использован
ESP-IDF **v5.5.6**, локальный commit SDK
`880a203ae603d08a94d06aa01e0d6761958e5e9e`.

## Выполненные команды и результаты

| Проверка | Фактический результат |
| --- | --- |
| `sh experiments/np09/tests/run.sh` | **PASS**: 24 unittest, 4/4 negative mutation controls, C `np09_hil_run` на host SDK mock, 8 injected SDK failures и bad-metric rejection, ASan/UBSan, Clang analyzer, запрет опасных API |
| `sh experiments/np01/tests/run.sh` … `sh experiments/np08/tests/run.sh` | **8/8 host runners PASS** |
| `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212/212 PASS** |
| `python3 tools/s3_autopilot.py --mode offline --skip-build` | **30/30 PASS**, exit 0, ~160 s |
| `cd experiments/np09/idf && idf.py -DIDF_TARGET=esp32s3 build size` | **PASS**: `AUTORUN=n`, size tool **191433 bytes**, DIRAM **56371 bytes** |
| `idf.py -B build_hil_optin -DSDKCONFIG=/tmp/dg-np09-optin-sdkconfig -DSDKCONFIG_DEFAULTS=/tmp/dg-np09-authorized-future-mode.defaults -DIDF_TARGET=esp32s3 build size` | **PASS**: изолированный `AUTORUN=y`, size tool **201921 bytes**, DIRAM **57147 bytes**, ни одной прошивки |
| `xtensa-esp32s3-elf-nm` для default и opt-in ELF | Default: `app_main` присутствует, `np09_hil_run` отсутствует. Opt-in: оба символа присутствуют, также `np08_sdk_open`/`np08_sdk_teardown`. |
| `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 build size` | **PASS**, диагностическая single-app прошивка по-прежнему 204601 bytes, DIRAM 59843; NP-09 к ней не подключён |

Autopilot сохранил локальный игнорируемый отчёт:
`build/s3-autopilot/report-20261107T122835Z-88337.json`.
Промежуточные журналы сборок: `/tmp/dg-np09-20261107-*-build.log`.
Это локальные временные артефакты, не доказательство hardware origin.

## Ошибка среды, исправление, повтор

Первая попытка `export.sh` завершилась **FAIL ещё до компиляции**:
по умолчанию `python3` указывал на Python 3.14.7, тогда как установленная
среда ESP-IDF была `idf5.5_py3.11_env`. После явного добавления
`$HOME/esp/.idf-python311-bin` в начало `PATH` SDK обнаружил Python 3.11;
три перечисленные сборки завершились PASS. Исходники и тестовый oracle
для устранения ошибки не изменялись.

## Независимая проверка ограничений (не внешний security audit)

- `CONFIG_NP09_HIL_AUTORUN=n` в основной изолированной `sdkconfig` остаётся выключенным после двух сборок. Opt-in `y` использован **только** в отдельном build dir/config.
- Изолированные бинарники собраны с `CONFIG_ESPTOOLPY_FLASHSIZE=2MB`; реальные параметры ESP32-S3 N16R8 (16MB Flash) должны подтверждаться на конкретной плате. **Не прошивать эти артефакты** как готовую прошивку N16R8.
- `np09_hil_run` представляет одну синтетическую операцию custom `esp_event` loop. В коде нет доказательства безопасного завершения всех внешних producers, реального FreeRTOS task join или TCP/TLS close/cleanup.
- `validate_transcript.py` проверяет структуру текста, а не аппаратное происхождение лога. Вывод `TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)` нельзя считать HIL PASS.
- Выключены `CONFIG_SECURE_BOOT`, `CONFIG_SECURE_FLASH_ENC_ENABLED`, `CONFIG_NVS_ENCRYPTION` в исходной диагностической S3 конфигурации; single-app partition. Это не production security profile.
- H01–H13 из `docs/NP09_HIL_TEST_PLAN_20261106.md`: **NOT RUN** (H13 вне synthetic scope); отдельный HIL-план остаётся обязательным.

## Итог и следующий gate

**NP-09 offline preflight повторно PASS по указанным проверкам.**
Не выявлено регрессий в проверенных host/compile-only сценариях.
Это не подтверждает работоспособность или безопасность физической
ESP32-S3, Wi-Fi, Dahua, Telegram, OTA и антиотката.

Следующий переход только после **отдельного прямого разрешения**
на HIL на конкретной лабораторной плате (точная board identity,
резервные копии/recovery, partition layout, SHA-256 образа и операторский
контроль). Начать с H01–H03; H04–H11 и TCP/TLS lifecycle — отдельные этапы.
До аппаратных доказательств **PRODUCTION BLOCKED**, никаких Dahua mutations
или автоматического удаления.
