# NP-07 — проверка модели доказательств освобождения ресурсов

Дата: 2026-11-05. Репозиторий на Mac:
`/Users/getapp/Projects/dahua-watch-esp32`.

## Исходная точка и изменения Git

- Перед работой проверена ветка `lab/np06-worker-quiescence-20261105`,
  HEAD `224e8ca`; рабочее дерево было чистым.
- Создана независимая ветка
  `lab/np07-resource-release-proof-20261105`.
- ТЗ и **независимый oracle P01–P36** до исходников:
  `85623e9`.
- Модель, SDK-адаптер, host-тесты и security review:
  `76c220f`.
- Итоговый documentation commit — `git log -1` после фиксации отчёта.
- Старые NP-01..NP-06, рабочие компоненты прошивки и
  конфигурации Dahua **не изменялись**.

## Проверенная документация SDK / исходные факты

Локально прочитаны файлы установленного ESP-IDF **v5.5.6**
(`~/esp/esp-idf-v5.5.6`):
`components/esp_http_client/esp_http_client.c`,
`components/esp_event/include/esp_event.h`,
`components/esp_event/default_event_loop.c`.

- `esp_http_client_close` возвращает состояние транспортного
  закрытия. `esp_http_client_cleanup` в этой версии ещё раз вызывает
  `close`, **не проверяет его результат** и освобождает объект.
  `cleanup==ESP_OK` сам по себе не доказывает успешное явное закрытие
  транспорта или отсутствие посторонних ссылок на объект.
- `esp_http_client_cancel_request` закрывает и открывает новый socket.
  Его нельзя принимать за release.
- `esp_event_handler_instance_unregister` вызывает операцию
  unregister на default event loop. Успешный ответ означает
  подтверждение операции unregister, **но мы не проверили** на
  реальной SoC факт окончания уже выполняющихся callbacks и
  безопасность lifetime callback context.
- У NP-06 `PARKED` не означает `WORKER_EXITED` для NP-03.

Ссылки производителя:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/index.html
(ESP Event API в установленном локальном SDK: `components/esp_event/include/esp_event.h`; внешний URL раздела event loop отдельно не подтверждён).

## Реализованные модули

`experiments/np07/release_proof.[ch]`: одноразовый atomic ledger
с точным неизменным ticket `{epoch,serial,owner_id}`. Источник
операционных доказательств — обёртка над **fake** NP-03 HTTP backend.
Она записывает отдельные биты INIT_CREATED, APPLICATION_OK,
CLOSE_ATTEMPTED/CLOSE_OK, CLEANUP_ATTEMPTED/CLEANUP_OK и
NP03_RUN_OK. Сбой `perform`, неясный response, отрицательный
`close` или `cleanup` и нарушение порядка навсегда отмечают
FATAL. Даже после сбоя close вызывается попытка cleanup,
при наличии ранее созданного handle, **ровно один раз**.

`np07_worker_no_refs` и `np07_callbacks_quiesced` — две независимые
модельные проверки, подаваемые в `np06_owner_verify`.
Для положительного результата требуются все признаки корректного
NP-03-run, состояние NP-06 PARKED, закрытый STOP gate, нулевой
callback refcount, подтверждённый unregister и **отдельное**
host-свидетельство CALLBACKS_DRAINED. Модельный статус
RELEASE_CANDIDATE никуда не отправляется автоматически. NP-07
НЕ вызывает `np03_worker_joined`, `np03_callbacks_quiesced`
или `np03_publish`.

`experiments/np07/sdk_event_release.[ch]`: адаптер к **реальному**
`esp_event_handler_instance_unregister` (default event loop).
Даже при `ESP_OK` он возвращает WAIT: deregistration не даёт
проверенного callback drain. Реальная SDK-функция
`np07_sdk_callback_barrier` **всегда возвращает PENDING**;
положительное решение через неё недоступно. При ошибке unregister
— FATAL. В `app_main` код не подключён, вызовов на устройстве не было.

`experiments/np07/idf/`: отдельная **inert** ESP-IDF цель
`np07_release_proof_compile_only`. `app_main` пуст,
никаких network/API операций при запуске не предусматривается.
НЕ ПРОШИВАТЬ.

## Реально выполненные проверки

| ID / область | Команда / метод | Результат |
| --- | --- | --- |
| P01–P31 | `sh experiments/np07/tests/run.sh` | **31/31 PASS** |
| Review R37–R43 | Тот же runner: duplicate unregister; failure barrier; invalid args; пропуск CLOSE_OK/CLEANUP_OK/DRAIN proof; удерживаемый pthread callback при STOP | **7/7 PASS** |
| P32 | 3 временные C-мутантные копии, убраны close/cleanup/drain проверки; исходные тесты не менялись | **3/3 ожидаемо отвергнуты**, конкретные негативные assertions |
| P33 | Clang ASan/UBSan, static analyzer, `nm -u` в runner | **PASS**, ошибок в проверенных путях не зафиксировано |
| P34 | `cd experiments/np07/idf && idf.py -DIDF_TARGET=esp32s3 build size` | **PASS**, exit 0; реально скомпилированы `release_proof.c.obj`, `sdk_event_release.c.obj` |
| P35 / NP01..NP07 | `sh experiments/npXX/tests/run.sh`, XX=01..07 | **Все PASS**, exit 0 |
| P35 / TGCM | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212 tests OK**, exit 0 |
| P35 / S3 Autopilot | `python3 tools/s3_autopilot.py --skip-build` | **30/30 PASS**, exit 0; отчёт `build/s3-autopilot/report-20261105T211144Z-79157.json` |
| P36 | `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0, исходная прошивка NP-07 не использует |
| Повторный host stress | 3 отдельных запуска NP-07 runner после security review | **3/3 PASS** |

В host тестах P30 использованы четыре pthread callback producers
по 4000 попыток доступа, P31 — 30 000 последовательных enter/leave.
R43 обеспечивает предсказуемое реальное перекрытие STOP
с удерживаемым callback ref. Эти тесты не эквивалентны ESP32
multicore/ISR или реальной event-loop dispatch.

Размеры `idf.py size`:
- Isolated NP-07 compile-only: 191433 байта учтённых секций,
  DIRAM 56371 байт. Так как `app_main` не ссылается на модуль,
  linker может удалить его функции — размер **не показывает**
  реальную стоимость интеграции.
- Неизменённая основная диагностическая S3: 204601 байт
  учтённых секций, DIRAM 59843 байта.
- Для отдельной цели в логе указан тестовый flash-size 2MB;
  физическую S3-N16R8 с такой конфигурацией **не прошивать**.

## Незакрытые риски и результаты ревью

1. **Все положительные release proofs — host assertions.**
   NP-07 фиксирует возврат кода и модельные статусы;
   это не независимая диагностика истинного освобождения
   lwIP/esp-tls/mbedTLS/socket ресурсов.
2. **Реальный callback drain отсутствует.**
   `esp_event_handler_instance_unregister==ESP_OK` не
   переходит в CALLBACKS_DRAINED. Нет лабораторного
   event-loop barrier с демонстрацией отсутствия поздних
   обращений к освобождённому контексту, custom loop
   или других неинструментированных callbacks.
3. **PARKED не равен завершению FreeRTOS-задачи.**
   NP-06 оставляет task существовать между заданиями.
   Ни один признак NP-07 не должен переводиться в
   NP-03 `WORKER_EXITED` без отдельного пересмотра
   требований и доказательства `NO_RESOURCE_REFERENCES`.
4. **Нет отмены зависшего HTTP/TLS.** STOP из NP-06
   блокирует новые instrumented callbacks, но не прерывает
   `esp_http_client_perform`. Неизвестный remote side effect
   не становится безопасным после локального cleanup.
5. **Нет атомарной защиты admission/publish относительно
   Wi-Fi loss.** Producer может опубликовать событие в
   гонке с STOP; без единого сериализующего owner и
   платформенного барьера нельзя сертифицировать
   новое соединение как безопасное.
6. **После FATAL ledger не закрывает NP-06 STOP
   автоматически.** Owner будущей интеграции обязан
   вызвать stop и оставить ресурсы в защищённом
   RAM-quarantine до достоверного terminal state.
   В этом опыте ничего не освобождается автоматически.
7. **Любые доказательства могут быть подделаны
   вызывающим кодом.** `np07_note_barrier(...,true)`
   доступен host-тесту; нет проверенного SDK источника
   этого сигнала. Production-модуль должен скрывать API,
   а не полагаться на bool без авторитетной платформы.
8. **RAM-only epoch:** power loss/reboot теряет
   ledger и FATAL. Нет NVS recovery, durable дедупликации,
   доказанного TLS peer identity и hardware-release
   испытаний.
9. **Память и watchdog:** не измерены peak stack,
   heap, зависание owner, FreeRTOS priority inversion,
   multicore контеншн и ошибки при перегрузке.

Ни один тест не отправлял реальные HTTP-запросы, не
обращался к Dahua/Telegram и не менял конфигурацию,
Flash/eFuse/NVS/OTA, Wi-Fi или рабочий `app_main`.

## Итоговый gate и следующий безопасный этап

**NP-07 HOST MODEL VERIFIED** (31 исходный host case +
7 review cases, 3 mutation controls); **ESP-IDF COMPILE/LINK
ONLY**; **REAL RELEASE / HIL NOT VERIFIED**;
**PRODUCTION BLOCKED**.

Прежде чем связывать NP-07 с FR-01, требуется отдельная
NP-08 проверка owner-side lifecycle с истинным
платформенным барьером callback context и
FreeRTOS safe-point, а затем HIL на тестовой S3 с
test endpoint после отдельного разрешения на прошивку.
До подтверждения этих условий нельзя включать
новые реальные TCP/TLS операции, удаление Dahua
или объявлять готовность к production.
