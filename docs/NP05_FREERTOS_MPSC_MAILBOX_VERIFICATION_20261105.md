# NP-05 — MPSC FreeRTOS mailbox boundary (проверка 2026-11-05)

## Проверенная исходная точка

- Реальная база: чистый `lab/np04-serialized-owner-queue-20261105`, HEAD `225b9c0`.
- Создана независимая ветка `lab/np05-freertos-mpsc-owner-20261105`.
- `9539b66`: SPEC и независимый oracle M01–M36 записаны **до исходников**.
- `c1f5c6b`: model, SDK-port, host-fault tests, separate inert IDF target.
- Установлен ESP-IDF **v5.5.6** (Git `880a203a...`); локально изучены
  `freertos/queue.h` и параметры SDK (включена static allocation).
- Ни основной `app_main`, ни сетевые адаптеры Dahua/Telegram не менялись.

## Архитектура и ограничения

`experiments/np05/mpsc_owner.[ch]`: task-producers могут передавать
копии `np04_event` через backend интерфейс с проверкой результатов
SEND_OK/FULL/FAULT. `np05_mailbox` держит атомарные sticky-флаги
WIFI_LOST/OVERFLOW/FAULT. Потеря события из полной очереди требует
карантина, не повторной отправки с недостоверным состоянием.

Единственный serialized owner вызывает `np05_owner_pump`, передающий
событие далее в `np04_post` и сразу в `np04_owner_step`. Поэтому в
NP-04 остаётся **ровно один производитель**. Запуск и публикация
операций через `np05_owner_start/run/publish` проходят sticky-проверки.
Повторное выполнение HTTP, автоматический retry и удаление аккаунтов
не реализованы.

`experiments/np05/sdk_queue.[ch]`: реальный ESP-IDF
`xQueueCreateStatic(8, sizeof(np04_event),...)`,
`xQueueSendToBack(...,0)` и `xQueueReceive(...,0)`. Нет heap и
создания задач в этом модуле. Тестовая реализация той же очереди
использует `pthread_mutex` и ограниченное хранилище.

НЕТ `xTaskCreate`, task join, callback unregister/quiescence witness,
таймера реального deadline, безопасной отмены `esp_http_client_perform`,
сетевого admission barrier или интеграции с `app_main`. Положительные
JOINED/QUIESCED в host тестах задаются mock callbacks, не SDK.

Официальная документация производителя:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/system/freertos_idf.html

## Фактически запущенные проверки

| Проверка | Реальная команда / метод | Результат |
| --- | --- | --- |
| NP-05 host | `sh experiments/np05/tests/run.sh` | M01–M32 PASS, R37–R39 PASS, exit 0 |
| Инструментальный gate | ASan/UBSan, `clang --analyze`, `nm -u` из того же runner | M34 PASS, no reported defects in tested paths |
| 4 task producer host stress | M28, 4 pthread × 3 000 events с контролем capacity; уникальность 12 000 serial | PASS; только Mac mock, не FreeRTOS |
| Независимые mutation negative controls | 4 временные изменённые копии source, исходные oracle/tests без изменений | 4/4 ожидаемо обнаружены |
| ESP-IDF SDK declarations/link | `cd experiments/np05/idf && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | M33 PASS, exit 0; `mpsc_owner.c` и `sdk_queue.c` скомпилированы |
| NP-01 regression | `sh experiments/np01/tests/run.sh` | PASS |
| NP-02 regression | `sh experiments/np02/tests/run.sh` | PASS |
| NP-03 regression | `sh experiments/np03/tests/run.sh` | PASS |
| NP-04 regression | `sh experiments/np04/tests/run.sh` | PASS |
| TGCM regression | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | 212 tests OK |
| S3 host integration | `python3 tools/s3_autopilot.py --skip-build` | 30/30 PASS, exit 0; `build/s3-autopilot/report-20261105T203200Z-58328.json` |
| Existing diagnostic S3 firmware | `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0, size tool 204601 bytes/DIRAM 59843; NP-05 NOT linked into baseline |

**Мутационные контроли**: отключение установки `NP05_STICKY_OVERFLOW`
отвергнуто сценарием M08; игнорирование `NP05_RECV_FAULT` — M10;
игнорирование `NP05_STICKY_WIFI` — M12. Это подтверждает реакцию
тестов на конкретные ошибки, но не полноту тестового покрытия.
Четвёртый контроль проверил запрет ненулевого времени ожидания
при отправке в FreeRTOS queue (ожидаемый FAIL).

SDK compile-only `idf.py size`: 191433 bytes учитываемых секций,
DIRAM 56371 bytes; изолированный target имеет inert `app_main`,
поэтому linker dead-strip делает размер непригодным для оценки
ресурсов реального owner/worker.

## Отрицательные результаты и разбор

1. Обнаружены два одновременно выполнявшихся процесса `idf.py`
   с одним каталогом сборки и общим файлом журнала. Их результаты
   нельзя считать независимым воспроизводимым прогоном.
   Отдельная последовательная сборка `reconfigure build size`
   выполнена с exit 0. Причина возможного сбоя параллельных
   сборок по доступным журналам достоверно не установлена.
2. Первый M28 pthread stress fail произошёл из-за ошибки
   `do/while continue` в тестовом генераторе лимита событий.
   Исправлен сам генератор, oracle не изменялся.
3. Post-review R39 проверял reentrant owner: карантин во время perform
   означает **пропуск classify**, но однократные close и cleanup;
   ожидание исправлено на init+perform+close+cleanup, а не
   притворный happy-path. Этапы закрытия продолжают проверяться.
4. Дополнительный тест R37 первоначально выявил, что WIFI_LOST,
   поступивший во время mock HTTP perform, не переводил owner из ONLINE
   до возврата. Исправлено в `np05_leave`: при завершении owner
   выполняется проверка sticky и обработка stop в NP-04; R37 теперь
   проходит. Это не даёт возможности прервать уже блокирующий HTTP.

## Security review: production/HIL blockers

1. **Нет реального FreeRTOS task join.** Очередь передаёт *сообщение*,
   а не гарантирует завершение worker, освобождение HTTP handle или
   quiescence callbacks. Это остаётся HOST MOCK ONLY.
2. **Нет platform runtime/HIL.** Подтверждён только API compile/link;
   фактические многоядерные MPSC semantics, ISR safety и стек/heap под
   нагрузкой не проверялись. Сами ISR вызовы запрещены интерфейсом NP-05.
3. **Есть admission/stop TOCTOU.** Потеря Wi-Fi может конкурировать
   с возвратом `np05_owner_start/run/publish`. Sticky флаг отражает
   факт сообщения после его обработки, но не прерывает blocking I/O.
4. **Нет достоверного deadline.** Событие DEADLINE поступает извне;
   модуль не создаёт часы/таймер и не может остановить зависшую задачу.
5. **Очередь и её memory storage должны жить дольше всех producer.**
   Нет безопасной процедуры teardown после stop, нет worker join и
   гарантии остановки callback. Удаление очереди запрещено архитектурно.
6. **Нет durable recovery.** Reboot/power loss уничтожает volatile
   tickets/epoch, sticky fault и результаты. Не реализована idempotency
   удалённых side effects/отмена повторной отправки.
7. **NP-01..04 всё ещё можно вызвать напрямую.** Для production нужен
   единственный закрытый owner API, а не отдельные общедоступные модели.
8. **Не проверены реальные Dahua HTTP/TLS и Telegram SSL**, защита от
   LAN MITM, Secure Boot/Flash/NVS Encryption, signed OTA/anti-rollback,
   pressure handling и аппаратные регрессии.

## Решение по допуску

**NP-05 HOST MOCK VERIFIED** в пределах M01–M32/R37–R39;
**ESP-IDF COMPILE/LINK VERIFIED ONLY**;
**FreeRTOS runtime worker + TLS stop/drain UNVERIFIED**;
**HIL NOT RUN; PRODUCTION BLOCKED**.

Следующий безопасный этап NP-06: отдельно спроектировать и
протестировать действительное ownership/lifecycle задачи с
FreeRTOS event/termination protocol, платформенным deadline и
независимым callback quiescence witness. Сначала simulator +
SDK compile; физический HIL только после отдельного плана.
Никаких Dahua delete или рабочих токенов в лабораторном окружении.
