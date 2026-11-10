# NP-08 — owned event loop, producer STOP and callback quiescence

Дата: 2026-11-05. Лабораторный этап, без прошивки ESP32 и рабочих сетевых запросов.

## Исходная точка и контроль версий

- Проверены реальные файлы `AGENTS.md`, `README.md`,
  `SECURITY_PRODUCTION_PLAN.md`, `PRD.md`, `ARCHITECTURE.md`,
  `TASKS.md`, `DECISIONS.md`, `STATUS.md`, NP-06/NP-07.
- Исходная ветка `lab/np07-resource-release-proof-20261105`,
  чистый HEAD `f9ad286`.
- Новая ветка `lab/np08-private-loop-quiescence-20261105`.
- `4e56bac` — независимый контракт + frozen oracle L01–L39 до кода.
- `e80f1c5` — C11 lifecycle, SDK custom event loop, host fault injection,
  Pthreads, отдельная inert IDF target.
- `cf7f832` — независимый review fix: SDK post fault должен попасть
  в карантин ДО освобождения последнего lease, дополнительный R44.
- Итоговый документирующий commit — см. `git log -1`.

## Подтверждённые факты SDK

На Mac установлена и проверена версия **ESP-IDF v5.5.6**.
Прочитан реальный код:
`components/esp_event/include/esp_event.h`,
`components/esp_event/esp_event.c`.
В этой версии:

1. `esp_event_loop_create()` с `task_name=NULL` создаёт
   пользовательский loop **без выделенной FreeRTOS-задачи**.
   Выполнение callback происходит только при ручном
   `esp_event_loop_run()`, если никто не вызывает это API вне owner.
2. `esp_event_loop_run` может задержаться за пределами заданного
   времени; `ticks_to_run=0` — не доказанный upper bound WCET.
3. `esp_event_handler_instance_unregister_with` может
   отложить освобождение записи handler, если вызвано
   из текущего callback; NP-08 запрещает unregister при
   `dispatching`.
4. `esp_event_loop_delete` удаляет очередь и handlers,
   а собственную задачу удаляет лишь когда она существует;
   NP-08 не создаёт задачу.
5. В `esp_event_post_to` при ненулевом потоке producer
   и полной очереди возможна ошибка/тайм-аут; producer
   должен проверять результат и не терять сообщение молча.
6. SDK loop использует динамически выделенные внутренние
   ресурсы и mutex; поведение при pressure не проверено.

Эти сведения подтверждены чтением исходников SDK, но
**не выполнением event loop на физической ESP32-S3**.

## Архитектура и реализованные файлы

`experiments/np08/loop_owner.[ch]` — одноразовый и RAM-only
C11 owner state machine:
`ZERO → READY → REGISTERED → STOPPED → UNREGISTERED → DONE`,
ошибка → `FAILED` (необратимый карантин).
Exact immutable ticket `{epoch, serial, owner_id}`.
Только один owner изменяет состояние и вызывает dispatch,
unregister и delete. Producer task не вызывает их напрямую.

Producer допускается через CAS на `atomic_uint`:
старший STOP bit + счётчик активных отправок.
Порядок операций: `begin_post` → получение живой ссылки
на SDK loop → `esp_event_post_to(...,0)` →
`end_post`. STOP запрещает новые lease.
При SDK ошибке `FAILED` устанавливается **до**
уменьшения счётчика lease: это закрывает критическую
гонку между неверно успешным shutdown и потерянной записью.
Известные ошибки queue-full, SDK отказ, повторная сдача
lease и повторный entry не маскируются.

`experiments/np08/sdk_owned_loop.[ch]` — реальный исходный
адаптер ESP-IDF: собственный loop без задачи,
`esp_event_handler_instance_register_with`,
`esp_event_post_to`, `esp_event_loop_run`,
`esp_event_handler_instance_unregister_with`,
`esp_event_loop_delete`.
Встроенный trampoline допускает synthetic callback только
через `np06_callback_enter/leave` и точный ticket.
После STOP callback не должен получать operation-owned data.

Условие модельного завершения: STOP, ноль producer lease,
отсутствие dispatcher, NP-06 PARKED, NP-06 STOP,
ноль активных callback refs, успешные SDK unregister и
SDK delete. Только тогда модель выдаёт `NP08_RETIRED`.
Это означает удаление **конкретного custom loop по возвращённым
SDK статусам**, а не FreeRTOS worker join или полную
очистку TCP/TLS. При SDK ошибке объект остаётся
карантинированным, context нельзя удалять и повторно
использовать без отдельного recovery contract.

`np08_sdk_runtime_witness` **всегда PENDING**.
NP-08 не вызывает NP-03 `WORKER_EXITED`,
не ставит NP-07 `CALLBACKS_DRAINED` и не даёт
разрешения на реальную сетевую операцию.
Ни один SDK callback на плате в рамках NP-08 не запускался.

`experiments/np08/tests/test_owned_loop.c` — отдельный
pthread host double SDK event-loop с bounded queue,
таймаутами и ошибками. `experiments/np08/idf/` —
inert app_main и настоящие исходные SDK заголовки.
Цель не прошивать.

## Выполненные проверки и воспроизводимость

| Проверка | Реальная команда / способ | Результат |
| --- | --- | --- |
| Frozen L01–L34 | `sh experiments/np08/tests/run.sh` | **34/34 PASS** |
| Review R40–R44 | тот же runner: self-stop dispatch, paused post, late post, wrong event base, failing post racing STOP | **5/5 PASS** |
| Sanitizer + static | ASan, UBSan, Clang analyzer, `nm -u` в runner | **L36 PASS**, обнаруженных ошибок в тестируемых путях нет |
| Параллельные producer | L32: 4 pthread × 8000 попыток lease (32000 total) при STOP | **PASS**, ноль незавершённых refs |
| Контроль реального перекрытия | R41 и R44: mock SDK post действительно удерживается во время STOP | **PASS** |
| Отрицательные мутации | отключение STOP, lease-count и running-dispatch gate во временных копиях исходника | **3/3 обнаружены** исходными тестами |
| Повторные host-прогоны финального исправленного кода | 3× `sh experiments/np08/tests/run.sh` | **3/3 PASS** |
| Xtensa compile/link | `cd experiments/np08/idf && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0; real Xtensa `loop_owner.c.obj` rebuilt, `sdk_owned_loop.c.obj` present and linked into inert image |
| NP-01–NP-08 regressions | скрипты `experiments/npXX/tests/run.sh`, XX=01..08 | **PASS**, all exit 0, after `cf7f832` |
| TGCM tests | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212 tests OK**, exit 0, after final NP-08 fix |
| S3 Autopilot | `python3 tools/s3_autopilot.py --skip-build` | **30/30 PASS**, exit 0; ignored report `build/s3-autopilot/report-20261105T214111Z-89988.json` |
| Original S3 diagnostic | `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0, код NP08 не подключён |

Isolated target `idf.py size` ранее показал 191433 B
учтённых секций, DIRAM 56371 B (не фактическая цена NP-08:
inert app_main, возможен dead-strip неиспользованных функций).
Тестовая конфигурация Flash 2 MB **не предназначена для
рабочей ESP32-S3-N16R8**.
Исходная S3 диагностическая сборка: 204601 B,
DIRAM 59843 B; NP-08 не является частью основного образа.

## Ошибки и независимый review

- После первоначального host PASS обнаружено, что чтение
  изменяемого `sdk.handle` до producer lease создаёт
  опасность data race при одновременном owner delete.
  Исправлено до записи `e80f1c5`: сначала lease,
  затем чтение SDK handle.
- Фазы owner теперь меняются через проверяемый CAS,
  поэтому concurrent producer fault не может быть
  перезаписан позитивным STOP/DONE.
- После реализации R40–R43 обнаружено, что при SDK
  send failure сбой отмечался **после** освобождения
  последнего lease. Исправлено в `cf7f832`;
  R44 проверяет остановку с неуспешным SDK post.
- Первая автоматическая текстовая правка для R44
  остановлена на `assert`, исходники не менялись.
  Исправление внесено адресно, после чего тесты
  прогнаны повторно. Не выдавать PASS предыдущего
  кода за PASS исправления.

## Незакрытые safety/security риски

1. **Нет реального HIL event-loop/FreeRTOS на ESP32-S3.**
   Проверена компиляция и host double, не поведение
   настоящих callback scheduling, priority, heap.
2. **Вся топология контрактная, а не защищённая ABI.**
   Raw `esp_event_loop_handle_t` физически присутствует
   в публичной тестовой структуре; сторонний код может
   обойти post-lease или вызвать `esp_event_loop_run`
   из другой задачи. Production должен скрыть handle.
3. **Нет гарантированной остановки внешних producer.**
   Только instrumented tasks используют lease.
   Другие SDK event sources / ISR / драйверы могут
   нарушить допущение; не распространять на
   default event loop, esp_http_client HTTP callbacks.
4. **Нет bounded real-time shutdown.** Заблокированный
   producer внутри SDK или зависший callback может
   навсегда удержать lease. NP-08 возвращает WAIT,
   не удаляет ресурсы по таймауту и не принуждает
   чужую задачу через vTaskDelete.
5. **SDK post OK != delivery.** STOP может удалить
   pending queue entries без вызова callback.
   Нужен отдельный durable event ledger,
   если требуется доставка каждого события.
6. **PARKED не join.** NP-06/NP-07 не доказывают
   освобождение esp_http_client handle/mbedTLS/lwIP
   и никогда не принимают NP-08 RETIRED как
   автоматическое одобрение сетевого resume.
7. **Нет атомарного Wi-Fi network admission barrier.**
   STOP после активного TCP perform не отменяет
   уже отправленные пакеты и не доказывает
   их достоверный remote side effect.
8. **Memory-reset / rollback**: epoch, STOP и
   карантин находятся в RAM. Не реализована
   durable generation / NVS recovery.
9. **No actual SDK resource budgets:** не измерены
   размер custom loop queue, peak heap/stack,
   stack high-water mark и поведение при OOM.
10. **Нет настоящих TLS/Dahua/Telegram испытаний,**
    защиты LAN HTTP от MITM, Secure Boot/Flash
    Encryption/NVS Encryption/anti-rollback HIL.

## Gate

**HOST MODEL VERIFIED** для заявленного контракта и
проверенных сценариев; **SDK COMPILE/LINK ONLY**;
**CUSTOM LOOP HIL NOT RUN; TCP/TLS REAL RELEASE UNVERIFIED;
PRODUCTION BLOCKED**.

Следующий инженерный шаг — отдельный план HIL для
пользовательского event loop на **лабораторной** S3
с контролируемым синтетическим event source, полной
проверкой task identity и повторными stress/reset/OOM
экспериментами. Он требует отдельного согласования
прошивки тестовой платы. Никакой Dahua delete,
рабочих токенов или рабочей прошивки клиентов
в NP-08 нет.
