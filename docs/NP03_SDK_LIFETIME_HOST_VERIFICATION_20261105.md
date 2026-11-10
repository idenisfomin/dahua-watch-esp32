# NP-03 — проверка SDK HTTP handle lifetime на Mac (2026-11-05)

## Подтверждённая исходная точка

- Репозиторий: `/Users/getapp/Projects/dahua-watch-esp32`.
- Перед изменениями: чистая ветка `lab/np02-host-executor-evidence-20261105`, HEAD `7828f82`.
- Новая изолированная ветка `lab/np03-http-sdk-lifetime-host-20261105`; исходные файлы и конфигурации прошивки не изменялись.
- `experiments/np03/SPEC.md` и независимый `tests/ORACLE.md` зафиксированы **до реализации**, commit `8591bb4`.
- Код/тесты и review дополнения: `c8054f0`.
- ESP-IDF v5.5.6 (в рабочем Mac `~/esp/esp-idf-v5.5.6`), Git SHA `880a203a...`. Нет заявлений о фактическом SDK runtime или TLS HIL.

## Что реализовано

`experiments/np03/http_worker.[ch]`: one-shot host executor; до восьми tickets, точное сопоставление `{epoch,serial,owner_id}`, защита от повторного run/bind и синхронного reentry. Порядок для одного handle:
`init → perform → application classify → close → cleanup`. Classify допускается только после `perform==0`. Даже при ошибках после ненулевого init вызываются best-effort `close` и `cleanup` **по одному разу**. После вызова cleanup handle считается недействительным независимо от кода ошибки; нет retry, второго cleanup или новых операций.

`experiments/np03/sdk_http_port.[ch]`: thin wrapper с реальными именами `esp_http_client_init/perform/close/cleanup`, с синтаксическими HTTPS prechecks (HTTPS URL, CA PEM или bundle, имя сертификата не игнорируется, без auto-redirect, keepalive и автоматического auth-retry, синхронный режим, конечный timeout). Классификатор SDK порта ВСЕГДА возвращает `TP_AMBIGUOUS` — HTTP успех не приравнивается к подтверждённому состоянию Dahua/Telegram. Код порта существует только в изолированном примере и НЕ подключён к реальной прошивке.

`experiments/np03/idf/`: отдельная ESP-IDF compile-only цель с инертным `app_main`. Файл `sdk_http_port.c` действительно компилируется против настоящих заголовков IDF 5.5.6; сетевая функция никогда не вызывается. **Образ не предназначен для прошивки.**

## Проверенные официальные SDK API

Локально прочитаны `components/esp_http_client/include/esp_http_client.h` и `components/esp_http_client/esp_http_client.c` ESP-IDF v5.5.6:
- `esp_http_client_perform` по умолчанию блокирует вызывающую task; один handle нельзя использовать конкурентно из двух мест.
- `esp_http_client_cancel_request` закрывает текущий socket и открывает новый — НЕ завершает владение handle и НЕ используется в NP-03.
- `esp_http_client_close` возвращает код операции transport close.
- `esp_http_client_cleanup` внутри ещё раз вызывает close и игнорирует его код, затем освобождает объект handle. `ESP_OK` от cleanup сам по себе НЕ доказывает успешный transport close.
- Даже явный `close==ESP_OK` и `cleanup==ESP_OK` не доказывают окончание внешнего worker task или асинхронных callbacks.

Документация производителя: https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html.

## Реально выполненные тесты

| Область | Команда/метод | Результат |
| --- | --- | --- |
| NP-03 oracle | `sh experiments/np03/tests/run.sh` | X01–X30: **30/30 PASS**, exit 0 |
| Post-review | Тот же runner, R33–R35 | **3/3 PASS**: reentry, invalid outcome, дополнительные SDK prechecks |
| Sanitizers и Clang | X32, `-fsanitize=address,undefined`, `clang --analyze`, `nm -u` | **PASS**, no reported issue in exercised host paths |
| SDK declarations/link | `cd experiments/np03/idf && idf.py -DIDF_TARGET=esp32s3 build size` | **PASS**, exit 0; скомпилированы `http_worker.c`, `sdk_http_port.c`, `executor_evidence.c` |
| NP-01 regression | `sh experiments/np01/tests/run.sh` | **PASS**, включая N30 и S01–S03 |
| NP-02 regression | `sh experiments/np02/tests/run.sh` | **PASS**, включая E32 и S33–S35 |
| TGCM | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212 tests, OK**, exit 0 |
| S3 Autopilot | `python3 tools/s3_autopilot.py --skip-build` | **30/30 PASS**, exit 0; report `build/s3-autopilot/report-20261105T195413Z-34488.json` |
| Mutation negative control | Временные копии `http_worker.c` с игнорированием результатов close/cleanup, тесты НЕ менялись | **2/2 ожидаемо отвергнуты** отрицательными проверками X15/X16 |
| Основной S3 диагностический build | Последовательный `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0; `idf.py size` 204601 байт, DIRAM 59843, неизменённая диагностическая прошивка без NP-03 |

Изолированный NP-03 образ `0x2ec40` байт, `idf.py size` сообщил 191433 байта учтённых секций и 56371 байт DIRAM. Это **не** новая эксплуатационная S3 прошивка. Изолированная конфигурация сборки использовала дефолтные 2 MB Flash, тогда как целевая физическая плата ранее проверялась на 16 MB; образ НЕ прошивать.

## Ревью безопасности и остаточные ограничения

1. Положительные host результаты и SDK сборка НЕ проверяют реальную TLS цепочку/hostname, RTC, CA trust anchor, блокировку I/O, удалённый результат Dahua или доставку Telegram.
2. В `np03_run_once` нет FreeRTOS задачи и её реального join. Флаги `np03_worker_joined(...,true)`, `np03_callbacks_quiesced(...,true)` — только внешние host assertions, не доказательства. Они НЕ испускаются автоматически.
3. Синхронный `esp_http_client_perform` может блокировать owner; NP-03 не имеет физического таймера/стоп-механизма и не гарантирует bounded cancellation.
4. Межзадачная атомарность между Wi-Fi loss, обработкой очереди и admission НЕ реализована. `busy` предотвращает модельный синхронный reentry, но НЕ data races между FreeRTOS задачами.
5. Существующие NP-01/NP-02 интерфейсы доступны напрямую, в обход NP-03. Перед интеграцией потребуются opaque owner API и единый сериализующий контур.
6. Отсутствуют реальные callback unregistration + quiescence, подтверждённое владение handle и механизм sticky queue overflow на платформе; эти условия обязаны быть проверены независимо.
7. После RAM reset/quarantine можно потерять эпоху и состояние. Нет защищённого durable ledger, cross-reset дедупликации или exactly-once семантики внешних операций.
8. Обработка ошибки cleanup не означает, что ресурс действительно освобождён. Даже при cleanup==ESP_OK и close==ESP_OK реальные callback/worker lifetime остаются непроверенными.
9. S3 REST/Dahua auto-delete в текущий этап не включались. Реальные разрушительные операции остаются запрещены; нет HIL, Flash/NVS/eFuse/OTA или реальных сетевых вызовов.

## Итоговая приёмка

- NP-03 HTTP lifecycle **HOST MOCK VERIFIED** в рамках заранее определённого oracle.
- NP-03 SDK bridge **ESP-IDF COMPILE/LINK VERIFIED ONLY**.
- Real TCP/TLS stop/drain, FreeRTOS worker join и callback quiescence **NOT VERIFIED**.
- HIL **NOT RUN**.
- Production **BLOCKED**.

**Следующий безопасный этап:** отдельная NP-04 модель сериализованной owner-очереди с атомарным sticky overflow, ограниченной доставкой результатов и mock task join, затем стендовый fault-injection на SDK без реальных Dahua/Telegram вызовов. Не подключать транспорт к основной прошивке до независимого ревью и HIL.
