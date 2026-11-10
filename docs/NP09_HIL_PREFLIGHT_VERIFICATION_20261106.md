# NP-09 — HIL preflight: проверка подготовки, не аппаратное испытание

Дата: 2026-11-06. Исследование и действия выполнены на Mac,
`/Users/getapp/Projects/dahua-watch-esp32`.

## Исходная точка, требования и Git

- Проверено перед работой: `lab/np08-private-loop-quiescence-20261105`,
  чистый HEAD `427daa2`.
- Прочитаны `AGENTS.md`, `README.md`, `SECURITY_PRODUCTION_PLAN.md`,
  `PRD.md`, `ARCHITECTURE.md`, `TASKS.md`, `DECISIONS.md`,
  `STATUS.md`, NP-06/NP-08 source и предыдущий NP-08 отчет.
- Создана отдельная ветка `lab/np09-hil-preflight-20261106`.
- Независимые ТЗ, oracle P01–P27 и аппаратный HIL-план
  **до реализации**: коммит `4f94805`.
- Исходники, C synthetic candidate, host-тесты и валидатор:
  `5a98a3c`.
- Ignore только сгенерированного alternate CMake build:
  `f51123c`.
- Все изменения касаются `experiments/np09/`, документов
  и официальных project-status файлов.
- Рабочая прошивка `firmware/esp32s3/` и C3-прототипы
  **не изменялись**.

## Подтверждённые факты SDK

Локальная установка **ESP-IDF v5.5.6**. Проверены реальные
заголовки `esp_event`, `esp_heap_caps`,
`esp_system`, `freertos/task.h`:

- custom loop может создаваться с `task_name=NULL` без
  dedicated task; explicit `esp_event_loop_run` исполняет callback.
- `esp_event_loop_run(...,0)` не обеспечивает строгого
  ограничения длительности выполнения callback.
- `uxTaskGetStackHighWaterMark(NULL)` в этой версии возвращает
  минимальное свободное место в стеке вызывающей задачи
  **в байтах**.
- `esp_get_free_internal_heap_size`, `esp_get_free_heap_size`,
  `esp_get_minimum_free_heap_size`,
  `heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)`
  позволяют измерять разные свойства памяти, но не
  заменяют аппаратный мониторинг на нагрузке.
- Изображение runtime SDK и правдивость hardware log
  невозможно доказать, только скомпилировав C-код.

Официальные API:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/system/misc_system_api.html
и реальные заголовки установленного SDK.

## Реализованные артефакты

1. `docs/NP09_HIL_TEST_PLAN_20261106.md`: отдельно разрешаемая
   HIL-матрица H01–H13, board preflight, recovery/rollback,
   acceptance/failure criteria, safe stop, независимый источник
   operator evidence. H01–H13 **NOT RUN**.
2. `experiments/np09/SPEC.md`, `tests/ORACLE.md`:
   однократная последовательность и frozen negative criteria
   P01–P27. Дополнительные сценарии R28+ не подменяют oracle.
3. `experiments/np09/hil_probe.[ch]`: будущий лабораторный
   synthetic custom event loop, одна статическая NP06 session,
   NP08 owner, synthetic event ID=7, callback ownership check,
   последовательность open→post→dispatch→park→stop→retire.
   Не создаёт реальной network task, не вызывает Dahua/Telegram
   и не претендует на настоящий task join.
4. `experiments/np09/idf/`: отдельная ESP-IDF target;
   `CONFIG_NP09_HIL_AUTORUN=n` по умолчанию;
   `app_main()` при default config **инертен**.
5. `experiments/np09/validate_transcript.py`: строгая проверка
   формата serial-log и порядка событий. Успешный вывод
   только `TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)`.
   Нельзя подтверждать device provenance по такому тексту.
6. `experiments/np09/tests/`: 24 Python теста,
   четыре temporary source-mutation controls,
   отдельный C mock ESP-IDF для запуска **реальной C функции**
   `np09_hil_run` на Mac под ASan/UBSan и девять
   fault-injection сценариев.

## Фактически запущенные проверки

| Проверка | Команда / метод | Результат |
| --- | --- | --- |
| P01–P22 + R28–R29 | `python3 -m unittest discover -s experiments/np09/tests -p 'test_transcript.py' -q` | **24/24 PASS** |
| Отрицательные мутации | `python3 experiments/np09/tests/mutation_controls.py` | **4/4 DETECTED**: count, event order, heap consistency, END |
| R30 | Host C `np09_hil_run()` + mock SDK + `validate_transcript.py` | **PASS**, синтетический лог `SCHEMA_OK (NOT HIL)` |
| R31 | Host injection: create/register/post/dispatch/drop_callback/wrong_task/unregister/delete | **8/8** rejected |
| R32 | Host zero heap metric при C success | Parser rejected: **PASS** |
| R33 | ASan/UBSan, Clang analyzer, `nm -u` forbidden SDK symbols, safe-Kconfig scan | **PASS**, обнаруженных ошибок тестируемого кода нет |
| NP09 total runner | `sh experiments/np09/tests/run.sh` | **PASS**, повтор после кода и коммита |
| SDK default target | `cd experiments/np09/idf && idf.py -DIDF_TARGET=esp32s3 build size` | **PASS**, exit 0; `# CONFIG_NP09_HIL_AUTORUN is not set` |
| SDK opt-in target (build-only) | Новый `build_hil_optin`, отдельный `SDKCONFIG` в `/tmp`, `CONFIG_NP09_HIL_AUTORUN=y`, `idf.py ... build size` | **PASS**, exit 0, **NO FLASH** |
| Opt-in linkage | `xtensa-esp32s3-elf-nm build_hil_optin/np09_hil_preflight.elf` | `app_main`, `np09_hil_run`, `np08_sdk_open`, `np08_sdk_teardown` имеют символы в ELF; default ELF только `app_main` |
| NP01–NP08 | `sh experiments/npXX/tests/run.sh` для 01..08 | **PASS**, exit 0 |
| TGCM | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212 tests OK**, exit 0 |
| S3 Autopilot | `python3 tools/s3_autopilot.py --skip-build` после commit | **30/30 PASS**, exit 0; report `build/s3-autopilot/report-20261105T222456Z-6698.json` |
| Исходная S3 diagnostic | `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0, без NP-09 |

Информация `idf.py size`: NP-09 default inert 191433 B
учтённых секций, DIRAM 56371 B; отдельный opt-in build
201921 B учтённых секций. Это размеры собранных
изолированных артефактов, **не измерения RAM/stack под
нагрузкой на устройстве**. Основная диагностическая S3
не менялась: size tool 204601 B, DIRAM 59843 B.
Отдельные NP-09 проекты используют стандартную тестовую
конфигурацию Flash 2MB — **не прошивать** такую цель
на рабочую ESP32-S3-N16R8.

## Неуспешные первоначальные проверки и первопричины

1. Первый тест валидатора выявил **ошибку реализации**:
   парсер ожидал 11 записей вместо утверждённых 10.
   Он отвергал валидный синтетический журнал и
   пропускал один случай дублирования METRIC. Исправлены
   только индексы в parser, исходный oracle не ослаблялся.
2. Первый mutation runner ошибочно ожидал сбой именно
   `test_p09_missing_event`, но удаление проверки
   количества кадров надёжно ловит `R29`
   (поздняя запись после END). Уточнён negative
   control, парсер и исходный oracle не ослаблены.
3. S3 Autopilot первоначально **отказался** работать
   из-за незакоммиченных файлов NP-09. Не использовался
   `--allow-dirty`. Исходники закоммичены, generated
   alternate build исключён из Git, после чего Autopilot
   повторно пройден: 30/30 PASS.
4. Параллельно с оформлением NP-09 подготовлен отдельный
   общий ночной runner `tools/nightly_regression.py`. Он не входит
   в коммиты реализации NP-09: runner и его безопасный план
   отдельно сохранены коммитом `0677944`. Первоначальное
   наблюдение о незакоммиченном файле было промежуточным,
   а не окончательным состоянием Git.

## Security review и незакрытые release gates

- **HIL NOT RUN**: ESP32-S3 не прошивалась, serial-capture с устройства
  не получен, никаких аппаратных RAM/stack/PSRAM измерений не было.
- Opt-in image `CONFIG_NP09_HIL_AUTORUN=y` был лишь собран,
  а не установлен на устройство. Default `n` остаётся безопасным.
- H01–H13 — только аппаратный план. C-кандидат покрывает
  потенциальный H02; H04–H11 нагрузка/OOM/reset/power-cut
  ещё не реализованы как device tests и требуют отдельного плана.
- Строка `sdk=5.5.6` в candidate логируется как фиксированное
  ожидаемое значение, **не является независимой аттестацией**
  реально запущенной версии SDK. Нужна проверка operator
  и прошивки по SHA-256, board identity, bootloader/partition.
- Даже реальное H02 PASS означало бы только работу одного
  synthetic custom loop; это НЕ подтверждает отсутствия
  поздних внешних FreeRTOS/event-loop callbacks, освобождения
  HTTP/TLS или успешной сетевой Wi-Fi admission barrier.
- Parser можно обмануть поддельным текстом. Нужна независимая
  физическая операторская фиксация, не криптографический
  вывод из stdout. Не включать внешние секреты в логи.
- STOP не прерывает зависшие callback, producer или
  `esp_http_client_perform`; отсутствует bounded
  hardware watchdog/deadline proof и durable network epoch.
- Не проверены реальные Dahua API, Telegram TLS,
  production security (Secure Boot/NVS/Flash Encryption/OTA)
  и восстановление после отключения питания.

## Текущий статус

**NP-09 HIL PREPARATION COMPLETE / HOST MOCK VERIFIED /
ESP-IDF COMPILE-AND-LINK VERIFIED (DEFAULT + OPT-IN BUILDS) /
HIL NOT RUN / PRODUCTION BLOCKED.**

Следующий переход — **только после явного разрешения** на
прошивку конкретной лабораторной платы и независимой
проверки board/Flash/partition/recovery; далее H01–H03.
H04–H11 требуют отдельных hardware fault-injection этапов.
Без аппаратных свидетельств никакой NP03/NP07 release не
публикуется и автономное Dahua delete не активируется.
