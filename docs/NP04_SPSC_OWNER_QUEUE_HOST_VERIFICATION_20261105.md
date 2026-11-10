# NP-04 — Host-only SPSC owner queue and mock worker witness verification

Дата: 2026-11-05. Платформа проверки: подключённый Mac; ESP-IDF v5.5.6
(`~/esp/esp-idf-v5.5.6`, Git SHA `880a203a...`), Xtensa toolchain,
Apple Clang и pthread host test. Без firmware flash и без реальных сетевых вызовов.

## Входной Git baseline и коммиты

- Чистая исходная ветка: `lab/np03-http-sdk-lifetime-host-20261105`, HEAD `65361f9`.
- Создана отдельная ветка `lab/np04-serialized-owner-queue-20261105`.
- `bb482cb` — замороженные до реализации `experiments/np04/SPEC.md` и независимый `tests/ORACLE.md`.
- `a8fb619` — SPSC model, host tests and separate inert IDF build.
- `b45a265` — дополнительные R36/R37 security-review tests, не меняя frozen Q01–Q33.
- Итоговый documentation commit — см. `git log -1` на финальной ветке.

## Реализовано

`experiments/np04/owner_queue.h` / `owner_queue.c`:
- Статический ring на `NP04_CAPACITY=8` без выделения heap; только **один producer и один consumer**. Упорядочивание публикации событий через C11 atomic release/acquire.
- Отдельные атомарные sticky-флаги `WIFI_LOST`, `OVERFLOW`, `FAULT`. Потеря Wi-Fi сигнализируется вне очереди, даже когда она полная. Заполненная очередь возвращает FULL и отмечает OVERFLOW; владелец переводит NP-02/NP-01 в QUARANTINED.
- Точные билеты `{epoch,serial,owner_id}` и типы JOINED/QUIESCED/DEADLINE. Старые события игнорируются, если текущий слот не соответствует ticket.
- `np04_owner_start` последовательно вызывает NP-01 `tp_start`, NP-02 `np02_attach`, NP-03 `np03_bind`. Ошибка частичного admission -> quarantine, а не продолжение с неопознанным job.
- `np04_owner_run` вызывает только одноразовый NP-03 backend; `np04_owner_publish` допускает завершение лишь после уже проверенных NP-03 стадий. Новые внешние/сетевые операции не реализованы.
- Функции `worker_joined` и `callbacks_quiesced` в `np04_witness` предоставляются **тестом** и возвращают VERIFIED/PENDING/FAILED. Это лишь mock-verification: реальный FreeRTOS join и callback drain отсутствуют.
- Критическое переполнение и ошибки остаются зафиксированными до конца жизни объекта; никаких автоматических retry/replay или reset-пути в NP-04 нет.

`experiments/np04/tests/test_owner_queue.c`: негативные/граничные C тесты, включая конкурирующие producer/consumer pthread на **30 000 событий** при контролируемой нагрузке; это не доказательство корректности нескольких producer/ISR/ядер.

`experiments/np04/idf/`: полностью отдельный ESP-IDF target с инертным `app_main()`; NP-01/02/03/04 исходники и SDK HTTP port компилируются с настоящими заголовками. Реальных tasks, сети и SDK API в `app_main` нет. НЕ ПРОШИВАТЬ.

## Доказуемые результаты (фактически запускалось)

| Проверка | Команда/условие | Результат |
| --- | --- | --- |
| Основной NP-04 oracle | `sh experiments/np04/tests/run.sh` | **Q01–Q30 PASS** |
| Security review | Тем же runner: R34 wrap, R35 reentry, R36 fault during witness, R37 loss during mock perform | **4/4 PASS** |
| Host инструментальные проверки | `-fsanitize=address,undefined`, `clang --analyze`, `nm -u` | **Q31 PASS**, зафиксированных ошибок в проверенных путях нет |
| Дополнительные host-прогоны | 3 последовательных вызова того же runner до R36/R37 | **3/3 PASS**, каждый содержит pthread SPSC test |
| Независимые mutation negative controls | Временные копии C исходника с игнорированием OVERFLOW, WIFI_LOST или PENDING. Оригинальный oracle не менялся | **3/3 обнаружены** ожидаемыми негативными проверками |
| Isolated ESP-IDF compile/link | `cd experiments/np04/idf && idf.py -DIDF_TARGET=esp32s3 build size` | **Q32 PASS**, exit 0; проверено присутствие объектного `owner_queue.c.obj` и записи компиляции |
| NP-01 regression | `sh experiments/np01/tests/run.sh` | **PASS**, exit 0 |
| NP-02 regression | `sh experiments/np02/tests/run.sh` | **PASS**, exit 0 |
| NP-03 regression | `sh experiments/np03/tests/run.sh` | **PASS**, exit 0 |
| TGCM unit regression | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212 tests OK**, exit 0 |
| S3 Autopilot before and after security review | `python3 tools/s3_autopilot.py --skip-build` | **30/30 PASS дважды**, оба exit 0 |
| Existing S3 diagnostic image | `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0; это старый диагностический образ, NP-04 в `app_main` не подключён |

Изолированный NP-04 compile-only `idf.py size`: 191433 байта учтённых
секций, DIRAM 56371 байт. Inert `app_main` не ссылается на NP-04,
поэтому linker может удалить неиспользованные секции: этот размер **НЕ
является оценкой runtime-ресурсов NP-04**. Изолированная конфигурация
использовала default 2 MB Flash и НЕ предназначена для целевой S3-N16R8.

Существующая S3 диагностическая прошивка: `idf.py size` 204601 байт,
DIRAM 59843 байта. Никакого вывода об освобождении TCP/TLS ресурсов
на реальном устройстве из этих размеров делать нельзя.

S3 Autopilot отчёты (ignored Git paths):
`build/s3-autopilot/report-20261105T201117Z-42518.json` и
`build/s3-autopilot/report-20261105T201312Z-43504.json`.

## Ошибки, найденные и отражённые в истории проверки

1. Первый запуск host теста завершился ошибкой компиляции `-Wenum-conversion`:
   результат `np02_deadline` был по ошибке принят за `tp_result` вместо
   `np02_status`. Исправлено в `owner_queue.c`. Тестовый oracle не менялся.
2. Первая попытка S3 Autopilot отклонена его Git guard (dirty untracked NP-04
   source): `BLOCKED: Git has uncommitted files`, exit 2. Guard не отключали;
   код закоммичен и повторные чистые прогоны PASS.
3. Mutation-контроли показали, что удаление sticky overflow/loss или
   игнорирование PENDING приводит к ожидаемому провалу теста, а не к
   ложно-положительному PASS.

## Security review: незакрытые риски

1. **SPSC не равен MPSC:** допустим только один producer; другой worker
   или ISR одновременно с task вызывает нарушение контракта. Физические
   ISR и scheduler/hardware-memory-ordering не проверялись.
2. **Нет атомарного сетевого admission barrier.** Между проверкой sticky
   и реальным стартом I/O сигнал потери Wi-Fi может прийти конкурентно.
   Уже блокирующий `esp_http_client_perform` не прерывается этой очередью;
   NP-04 лишь замечает loss после возврата. Нельзя заявлять
   своевременную отмену или отсутствие TCP-пакетов после события потери.
3. **Mock witness не доказывает завершение настоящей задачи.** Нет
   `xTaskCreate`, task join, callback unregister, event-loop quiescence или
   освобождения TLS на физическом оборудовании. Положительное `VERIFIED`
   из теста — внешнее утверждение.
4. **Нет недоступного извне владельца.** К предыдущим NP-01/NP-02/NP-03
   API можно обращаться напрямую в обход NP-04. Для production нужен единый
   закрытый owner API и проверенная сериализация всех вызовов.
5. **RAM-only sticky:** reboot/power loss уничтожает флаги, epoch
   и pending tickets. Нет durable recovery или exactly-once семантики.
6. **Подтверждение после публикации неатомарно со sticky.** Если loss
   приходит ровно после последней проверки, модель не откатывает
   уже опубликованный результат; только HIL+другая архитектура admission
   может обосновать требования безопасности.
7. **Никаких реальных SDK task API.** Отдельный ESP-IDF build проверяет
   компиляцию, не concurrency/scheduling на SoC или ISR safety.
8. **Сетевые и device security gates открыты:** настоящий Wi-Fi reconnect,
   TLS chain/hostname, Dahua HTTP MITM, сертификаты Telegram, memory
   pressure, watchdog, Flash/NVS/eFuse, OTA/rollback и HIL не проверялись.
   Auto-delete полностью OFF, production BLOCKED.

Локально проверен `components/freertos/FreeRTOS-Kernel/include/freertos/queue.h`
ESP-IDF v5.5.6: API возвращает `errQUEUE_FULL` при невозможности поставить
событие в очередь; реальный FreeRTOS adapter при будущем подключении должен
сохранить такую же отказобезопасную реакцию. Однако NP-04 пока НЕ использует
FreeRTOS queue.

## Итог и рекомендуемый следующий этап

- NP-04 — **HOST MODEL VERIFIED** в границах замороженного oracle,
  review cases и pthread stress.
- ESP32-S3 исходник — **ESP-IDF COMPILE/LINK ONLY**.
- Реальный TCP/TLS stop/drain, task join, multi-producer bridge,
  callback quiescence — **UNVERIFIED**.
- HIL — **NOT RUN**; PRODUCTION — **BLOCKED**.

Следующий безопасный шаг NP-05: предварительный контракт и
негативный oracle для единого FreeRTOS owner/producer topology
(реальная MPSC очередь/critical-stop signal, ограниченное worker
lifetime и timeout handling), сначала только SDK mocks,
затем отдельный протокол HIL на тестовой S3 с явным разрешением.
Нельзя подключать Dahua delete и рабочие клиентские секреты.
