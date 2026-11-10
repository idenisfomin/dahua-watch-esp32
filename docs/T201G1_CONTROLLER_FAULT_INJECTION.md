# T201-G1 — реальный controller под host fault injection

2026-10-31. Исходная ветка lab/t201g-s3-wifi-diagnostic, чистый HEAD
12f9e272bbe1c70f782636eb78274ff2cc8af99f; новая ветка
lab/t201g1-controller-fault-injection. SDK v5.5.6,
880a203ae603d08a94d06aa01e0d6761958e5e9e. Физических действий нет.

## Архитектура и oracle

Предварительные требования: tests/CONTROLLER_ORACLE.md.
Исходный main.c разделён на тонкий app_main и controller.c/.h. Firmware вызывает
controller_boot один раз и controller_pump из owner task. Host test включает
ТОТ ЖЕ controller.c для проверки private invariants, подменяет только SDK headers
и функции на контрактные минимальные stubs (не ABI SDK). Второй автомат не написан.
observer.c также один и тот же. Ни условного HOST-изменения поведения, ни
сброса production state в сценариях нет: каждый тест — новый процесс.

Границы: callback только enqueue metadata; input только submit/zero команды;
owner обрабатывает timers, events, command, вызывает Wi-Fi и пишет error buffer.
Host queues моделируют capacity/FIFO и защищены mutex; это свойство mock RTOS,
не mutex в настоящем event callback. FreeRTOS callback выполняет xQueueSend(...,0).
Bootstrap/input task scheduling аппаратно не моделируются: xTaskCreate stub
инжектирует результат, а ввод проверяется через общий submit/parser. Сборка UART-строк проверяется общей input_byte; фактическое поведение VFS/UART требует HIL.

## Таблица операций и переходов

| Операция | Предусловие | Успех | Частичный отказ / ресурсы / повтор |
| --- | --- | --- | --- |
| boot | Первый вызов | Static queues, netif/event init, три callbacks, input task | FAULTED, уже созданное удерживается; boot повтор отвергнут |
| register | Успех предыдущей стадии | Сохранён handle | Частичные registrations остаются; targets static, unregister/free отсутствуют |
| ARM | Не FAULTED, точная строка | armed=true, радио off | Invalid input без side effects; после FAULTED не действует |
| JOIN | ARM, initialized=false, валидные ASCII токены | new/attach/default handlers/init/RAM/mode/config/start | initialized выставлен до new; любая ошибка sticky FAULTED, последующие стадии не вызываются |
| CONNECT | started, нет pending connect/disconnect/IP | attempt++, active DHCP timer, SDK connect | SDK ошибка FAULTED; повтор во время попытки не вызывает SDK |
| DISCONNECT | started и активная попытка/link/IP, не disconnecting | IP invalid, waiting DISCONNECTED, SDK disconnect | Ошибка FAULTED; до наблюдения disconnect повторный connect запрещён |
| MARK | started, armed, нет pending marker | marker_pending, SDK post | Post failure FAULTED; на deadline 5 s FAULTED, поздний ACK не отменяет |
| DHCP_STOP | started и netif | IP invalid, DHCP timer выключен | Любая не-OK ошибка FAULTED; ALREADY_STOPPED сейчас тоже fail-closed |
| STOP | started | SDK stop, started=false | stop error FAULTED, повтор не вызывает SDK; ни free, ни deinit |

Любой FAULTED запрещает все команды SDK; callback может продолжать приходить,
но state не оживает. После STOP новый JOIN/start не разрешён. Удержание ресурсов
— осознанный карантин до reboot, не доказательство radio-off при ошибке stop.
Internal rollback/producer cleanup не доказаны; повторных destructors нет.

## Исправленные дефекты

- Assertion-prone create_default_wifi_sta заменён проверяемыми публичными шагами.
- dropped load/store заменён CAS saturating increment; static_assert требует
  lock-free atomic unsigned. CAS lock-free, но не обещает wait-free latency.
- Command queue overflow теперь тоже fail-closed, а не только сообщение.
- Явные connecting/marker_pending позволяют deadline от timestamp=0.
- Timeouts обрабатываются ДО queued events: ACK/GOT на/после deadline не скрывают
  отказ. Это срок обработки owner, не точная задержка производителя.
- CONNECT до JOIN/после STOP/повторный pending запрещён; late GOT после
  DISCONNECT/STOP не validated. Late DISCONNECTED новой попытки всё ещё
  не имеет source ID и может безопасно деградировать диагностику.
- UART assembler сохраняет discard до newline даже через EOF/частичные чтения;
  suffix переполненной строки не становится новой командой (S41).
- JOIN парсится с точными ограничениями токенов, без sscanf разбиения длинного
  SSID на новые поля. Extra fields/whitespace/control characters отвергаются.
- snapshot не выставляет validated после critical fault.
- Fault от потерь не печатается заново каждые 10 ms при неизменном состоянии.

Transport всегда CLOSED. Snapshot validated не является source correlation,
attempt — номер контроллера при обработке, producer/time origin UNKNOWN.

## SDK evidence

Локальные пути относительно установленного ESP-IDF; точный SHA выше:

- components/esp_wifi/src/wifi_default.c:418–425,
  esp_netif_create_default_wifi_sta: assert(netif), ESP_ERROR_CHECK attach/defaults.
  Оригинальный helper не мокается как обычный nullable API; он больше не вызывается.
- wifi_default.c:361–379 esp_netif_attach_wifi/esp_netif_attach_wifi_station:
  s_wifi_netifs публикуется ДО create_and_attach. Поэтому на attach failure
  netif нельзя бездумно free; diagnostic сохраняет его и запрещает retry.
- wifi_default.c:191–285 clear/set_default_wifi_handlers: registration errors
  проверяются, но rollback не доказывает успешный unregister каждого handler.
- components/esp_netif/lwip/esp_netif_lwip.c:1030–1059 destroy/void IPC;
  :212–236 IPC; :1435–1499 DHCP callback: post error может только логироваться.
- components/esp_event/esp_event.c:955–1040 post копирует payload и возвращает
  ошибку allocation/queue; :887–950 unregister не очищает queued posts.
- components/esp_wifi/src/wifi_init.c:526–545 — connect/disconnect wrappers
  внутреннего драйвера; полная quiescence закрытого кода не установлена.

Подробнее прежние T201B/T201D SDK audits. SDK и его assertions не менялись.
Контроллер обрабатывает публичные возвращаемые ошибки, а не все внутренние abort.

## Матрица 40 требований / сценарии runner

S1–S16 — ordinal API failure в реальном boot/JOIN; каждый выполняется отдельно.
Номер S не совпадает с номером требования, соответствие ниже.

| Требования | Evidence | Результат и граница |
| --- | --- | --- |
| 1 netif_init, 2 event loop | S3,S4 | PASS sticky fault |
| 3–5 callback registration | S5,S6,S7 | PASS partial registrations retained |
| 6 netif creation | S9 | PASS nullable esp_netif_new; НЕ assertion-helper mock |
| attach/default handlers дополнительно | S10,S11 | PASS quarantine |
| 7–11 Wi-Fi init/storage/mode/config/start | S12–S16 | PASS, RAM order/nvs=0/WPA2/PMF assertions |
| 12 connect, 13 disconnect, 14 stop | S20,S21,S22 | PASS no resume |
| 15–20 повторные/неправильные команды | S30,S31,S38 | PASS no unintended SDK calls |
| 21 DHCP timeout | S32 | PASS 29999999/30000000 us, start at zero |
| 22 DHCP stop | S23 | PASS sticky error |
| 23–24 late GOT | S31 | PASS after disconnect/stop, no validation |
| 25–26 LOST/duplicates | S38,S39 | PASS observer/controller dispatch |
| 27–28 late/missing ACK | S33 | PASS predeadline tick, timeout then queued ACK |
| 29 event queue overflow | S35 | PASS 40 posts / capacity32 / dropped8 |
| 30 command queue overflow | S36 | PASS fifth command dropped, no connect |
| 31 queue creation | S1,S2 | PASS boot fault |
| 32 dropped record | S34–S36,S40 | PASS saturation and queue loss |
| 33 sequence overflow | S37, observer tests | PASS no wrap |
| 34 input task creation | S8 | PASS no resume |
| 35 partial callbacks | S5–S8 | PASS targets retained; actual RTOS unregister not invoked |
| 36 callback in FAULTED | S1–S16 where queues exist, no_resume | PASS no state recovery |
| 37 duplicate processing | S38,S39 | PASS repeated loss/IP |
| 38–39 double free/UAF | All + ASan/UBSan | No destructor path; static targets, no controller free. SDK internal heap UNKNOWN |
| 40 no dangerous resume | no_resume after failures | PASS ARM/JOIN/CONNECT/STOP do not call SDK |

Additional S24 post failure, S25 snapshot failure. S34: 4 pthreads ×10000
increments =40000 exactly, then UINT32_MAX saturation. S39: 20000 controller
events. S40: callback 10000 + input10000 against worker10000 pumps through
mutex-backed queues, TSan. Owner-only state remains owner-only.

Deterministic interleavings: queue ACK/GOT after advancing to deadline;
DISCONNECT→late GOT→CONNECT before/after DISCONNECTED; STOP→late GOT;
queue overflow before pending CONNECT. Both event-first and command-first
sequences inspected. This is not exhaustive model checking of FreeRTOS.

## Парсер и секреты

S41 проверяет EOF-разрывы, overlong suffix STOP и сборку CONNECT по частям.
S30 проверяет unknown, empty, missing separator, empty SSID, short/overlong
password, extra fields, tab/CR, unterminated112-byte buffer, commands in wrong
state. Fixtures только fixture-test/fixture-password. Runner проверяет полный
captured output на оба этих значения (не только happy path).
submit zeroes локальную command; тест проверяет каждый байт. Перед wifi_start
stub проверяет, что ещё живой wifi_config_t уже zeroed. Failure paths reviewed
на wipe cfg и временных SSID/password; ASan не разрешает проверять мёртвый stack.

UART libc buffer, RTOS queue slots и внутренние SDK copies могут удерживать
данные в RAM. Нельзя обещать абсолютное удаление всех копий. Terminal local echo
и history должны быть выключены; исключительно synthetic test credentials.
SSID не подтверждает изоляцию AP. Firmware не печатает ввод или payload.

## Безопасная диагностика ошибок

checked логирует только constant API name, rc, observation time, controller attempt.
Дополнительно bounded error buffer 16 записей (API constant pointer, rc, время,
attempt), saturating count пропущенных error records. Записи создаёт только owner.
Это append-only buffer, не динамический журнал. SDK global logging не включается.
Callback diagnostics имеют UNKNOWN source. sdk esp_event_post failure внутри
DHCP может остаться невидимым: наша очередь dropped его НЕ обнаруживает.

Будущий instrumentation plan: отдельная копия SDK, counters/timestamp/numeric
producer IDs в post failure branches и lifecycle boundaries; не копировать
payload/SSID/MAC. Нужны bounded ring и dropped при переполнении самого ring.
Не использовать перехват всех printf с попыткой постфактум редактировать секреты.
Установленный SDK не модифицирован.

## Память/Flash/конфигурация

Event queue32 и command queue4×112 bytes — static. В Xtensa map event storage
1024 bytes (record32), command storage448, errors384; input assembler ещё112 bytes.
Не переносить host sizeof на Xtensa.
Input stack4096, ESP_MAIN_TASK_STACK_SIZE=3584. Новые буферы ошибок фиксированы16.
Wi-Fi init heap — внутренняя динамика SDK, off-line размер bin не измеряет peak.
PSRAM выключена; 16MB Flash configured, single-app factory1MiB @0x10000,
NVS24K @0x9000, phy_init4K @0xf000. nvs_enable=0, WIFI_STORAGE_RAM,
PHY calibration persistence off. Наличие nvs_flash component/partition не
доказывает запись. Отсутствие вообще всех Flash writes аппаратно не доказано.
Interrupt WDT300ms; task WDT5s, idle monitoring обоих CPU, panic option off —
существующие настройки не отключались. Heap/stack watermark/radio-off — HIL UNKNOWN.

## Команды и результаты

- `sh firmware/esp32s3-diagnostic/tests/controller_host/run.sh` — реальные
  controller/observer, ASan+UBSan, Clang Analyzer; /tmp/t201g1-controller-asan.log.
- `CONTROLLER_TSAN=1 sh firmware/esp32s3-diagnostic/tests/controller_host/run.sh`
  — отдельный TSan, /tmp/t201g1-controller-tsan.log.
- `T201G_TSAN=1 sh firmware/esp32s3-diagnostic/tests/run.sh` — observer/gate,
  /tmp/t201g1-observer-gate.log.
- T201-C/D/E runner с T201C_SANITIZERS=1; T201-F; STA с WIFI_STA_SANITIZERS=1;
  state machine с WIFI_SM_SANITIZERS=1; retry/snapshot/MD5/RPC2
  (RPC2_TEST_SANITIZERS=1)/HTTPS/T104-C/D1: /tmp/t201g1-regressions.log.
- `. ~/esp/esp-idf-v5.5.6/export.sh` (PATH с ~/esp/.idf-python311-bin), затем
  `idf.py reconfigure build size` из diagnostic: /tmp/t201g1-build.log.
- gen_esp32part.py бинарной таблицы — офлайн; nm production ELF и
  compile_commands.json — исключение diagnostic sources/symbols.

Числа финальной сборки и итоговые exit codes зафиксированы STATUS.md.

## HIL readiness

Полная проверка устройства не выполнялась. Security state/revision/актуальный
USB interface/содержимое Flash UNKNOWN. Следовать T201G_HIL_EXECUTION_PLAN.md;
никакого подключения к USB, AP или Dahua этим заданием не разрешено.
Следующий этап: отдельно разрешённый запуск на выделенной S3/изолированной AP,
наблюдение порядка SDK событий, heap/stack/WDT и post failure instrumentation.


## Итог проверки

Все перечисленные команды завершились exit 0. Controller runner: 34 сценария,
ASan/UBSan и отдельный TSan; анализ реального controller TU — 0 диагностик.
Финальная сборка после изменений UART: bin738992, image738877, DIRAM111299,
factory free30%. Source/SDK/public ABI compilation подтверждены ESP-IDF build,
но аппаратные гарантии не подтверждены. Map фиксирует размеры статических буферов.
Установленный SDK чист; production compile graph и ELF diagnostic symbols не содержат.
Границы полной офлайн-приёмки: public API failures, очереди и retention policy.
SDK-private cleanup/free/скрытые post errors остаются документированными HIL блокерами.
