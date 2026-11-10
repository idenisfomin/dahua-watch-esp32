# T-201-D — корреляция STA событий и безопасная блокировка

Дата: 2026-10-30. Основание: `2c1c855331671f8643954f06df235a767c094e3b`.
Ветка: `lab/t201d-sta-event-correlation`. Только офлайн.

## Критерии, сформулированные до изменения кода

1. Ни старое GOT_IP с другим указателем, ни с повторно использованным
   адресом не должны создавать ONLINE нового сеанса.
2. Поскольку payload не содержит идентификатора попытки, новый сеанс
   запрещён: максимум одна публикация STA в SDK и один вызов connect за boot.
   Ограничение относится также к неуспешному connect и частичной инициализации.
3. Повторный start после публикации ресурсов возвращает INVALID_STATE без
   аллокаций, регистрации callbacks или вызовов драйвера. После stop — FAULTED.
4. Backoff и DHCP timeout остаются неизменными в link state machine;
   при наступлении срока второй попытки сервис переходит в FAULTED до
   вызова esp_wifi_connect. В WAITING старый GOT_IP не принимается.
5. Stop закрывает event gate до cleanup; unregister предшествует удалению
   callback targets. Cleanup error остаётся sticky, повторных destructors нет.
6. Первый сеанс на чистом boot допускает нормальный ONLINE, duplicate GOT_IP
   не дублирует IP_READY; потеря IP закрывает сессии. Переполнение — fail-closed.
7. Никакого сброса защитных latch через API; восстановление только через
   отдельно контролируемый полный reboot. Автоматического reboot нет.

Предусловие: сервис — единственный владелец STA с начала boot; до него
никто не запускал STA и не постил синтетические WIFI/IP события. Это
контракт интеграции, не проверяемая идентичность источника события.

## Проверенный SDK и первопричина

Локально прочитан `/Users/getapp/esp/esp-idf-v5.5.6`, exact tag `v5.5.6`,
HEAD `880a203ae603d08a94d06aa01e0d6761958e5e9e`, `git status --short` пуст.
Ни SDK, ни его submodules не менялись. Номера ниже относятся к этому SHA.
Ссылки ведут на официальный исходник; анализ сделан по установленным файлам,
а не по документации другой версии. Веб-загрузка versioned HTML в этой
сессии не удалась; соответствующий локальный `docs/en/api-guides/wifi.rst`
прочитан непосредственно.

### 1. Может ли старое GOT_IP доставляться после stop/start?

**Сам esp_event не запрещает доставку старого payload новому обработчику.**
[`esp_event_post_to`, esp_event.c:955–1020](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_event/esp_event.c#L955)
копирует payload (в том числе значение указателя, без владения netif) и
помещает запись в FIFO через `xQueueSendToBack`.
[`esp_event_loop_run`, :642–740](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_event/esp_event.c#L642)
сначала получает запись, затем берёт mutex и выбирает **текущий** список
handlers. В `esp_event_post_instance_t` нет instance handler или generation:
[`private_include/esp_event_internal.h`](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_event/private_include/esp_event_internal.h#L111).

Уже поставленное событие может пережить unregister/register, если между
ними event task не успела обработать запись. Даже извлечённая запись
может ожидать mutex. Это вывод о механизме dispatcher, **не доказательство
всего hardware-сценария T201-C**.

Для false ONLINE нужно дополнительно доказать, что старый payload попадёт
в фазу CONNECTING нового сеанса. FIFO может поставить старый GOT_IP перед
новым STA_START; тогда автомат в DISABLED его отвергнет. Mock T201-C
доставлял старый GOT_IP уже после нового START и сам по себе не доказывал
достижимость именно этого порядка в SDK. Полная достижимость ABA для
реального stop/deinit/init/start **не подтверждена и не опровергнута**.
Не называем её найденным аппаратным exploit.

### 2. Что гарантирует успешный unregister?

[`esp_event_handler_unregister_with_internal`, esp_event.c:887–931](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_event/esp_event.c#L887)
и `esp_event_handler_instance_unregister_with` (:944) используют тот же
recursive mutex, что и dispatcher. Из отдельной owner task unregister
ждёт текущую обработку, затем удаляет registration. При корректном instance
и успешном результате этот callback больше не исполняется по данной
регистрации. Это позволяет освободить нашу очередь после удаления всех
трёх registrations. Вызов из самого callback использует deferred removal;
наш API запрещает такой контекст. Гарантия не распространяется на новую
регистрацию той же функции и не останавливает производителей событий.

### 3. Удаляется ли очередь?

Нет: unregister меняет список handlers и не извлекает queued posts.
Отдельный [`esp_event_loop_delete`, esp_event.c:750–805](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_event/esp_event.c#L750)
останавливает loop, удаляет handlers и **выбрасывает** очередь. Это не
«обработать всё», не локальная очистка STA и не разрешение продолжать
публикации по уже освобождённому loop handle. Shared default loop сервису
не принадлежит; разрушать его здесь нельзя.

### 4. Можно ли использовать поколение?

[`ip_event_got_ip_t`, esp_netif_types.h:130–136](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/include/esp_netif_types.h#L130)
содержит netif, IPv4 info и ip_changed; source epoch отсутствует.
Callback-time epoch или handler_arg обозначит **время доставки**, а не
создания payload. Он полезен для уже скопированных собственных сообщений,
но не отличает старый SDK event после re-register. Сравнение IP или BSSID
тоже не является идентичностью попытки: адрес и AP могут совпасть.

[`esp_netif_internal_dhcpc_cb`, esp_netif_lwip.c:1435–1499](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/lwip/esp_netif_lwip.c#L1435)
постит GOT_IP из lwIP; при ошибке post только логирует её.
[`esp_netif_destroy_api`, :1030–1059](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/lwip/esp_netif_lwip.c#L1030)
освобождает netif обычным free. Уникальность адреса во времени не обещана.
Для disconnect/connect даже повторная аллокация не нужна — указатель тот же.

### 5. Какие публичные API дают синхронизацию?

- `esp_event_handler_instance_unregister`: завершение соответствующего
  in-flight callback из owner task, но не drain FIFO и не stop producer.
- `esp_event_post` + собственный ACK-handler могут быть FIFO-маркером:
  при успешном post и полученном ACK завершена доставка предшествующих
  записей. Это **не барьер будущих событий**, в том числе событий,
  порождённых более ранним callback, но поставленных уже за маркером.
  Нужны остановленные producers, bounded ожидание ACK и fail-closed при ошибке.
- [`esp_netif_tcpip_exec`, esp_netif.h:1068–1078](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/include/esp_netif.h#L1068)
  исполняет callback в TCPIP-контексте. `esp_netif_dhcpc_stop` также вызывает
  синхронный IPC. Они не очищают default esp_event queue и не гарантируют,
  что последующий WIFI_CONNECTED handler снова не запустит DHCP.
- [`esp_netif_lwip_ipc_call_msg`, :212–236](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/lwip/esp_netif_lwip.c#L212)
  использует `tcpip_send_msg_wait_sem`; локальный lwIP
  `components/lwip/lwip/src/api/tcpip.c:442–468` реализует mailbox + semaphore,
  либо core lock. Текущий sdkconfig: TCPIP_CORE_LOCKING выключен.
  IPC даёт синхронизацию с TCPIP task, а не с независимой event task.
- `esp_event_loop_delete_default` удаляет весь loop, не решая безопасную
  остановку внешних производителей. Это отдельная интеграционная операция.

[`esp_netif_dhcpc_stop_api`, :1571–1608](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/lwip/esp_netif_lwip.c#L1571)
останавливает DHCP и может **запустить LOST_IP timer**.
[`esp_netif_ip_lost_timer`, :1503–1541](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/lwip/esp_netif_lwip.c#L1503)
проверяет активность netif по указателю. В изученном `esp_netif_lwip_remove`
(:921) нет отмены этого таймера; это дополнительная причина не объявлять
простой «DHCP stop + один marker» полным доказательством quiescence.
Это наблюдение кода, а не отдельно подтверждённый timer ABA на устройстве.

### 6. Отличается ли reconnect от полной инициализации?

Да. При reconnect netif и регистрации остаются прежними; при полном
цикле могут меняться объекты, но очередь default loop остаётся общей.
[`wifi_default.c:80–148, 191–212`](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_wifi/src/wifi_default.c#L80)
обрабатывает START/STOP/CONNECTED/DISCONNECTED через текущий
`s_wifi_netifs[WIFI_IF_STA]`. CONNECTED запускает
[`esp_netif_action_connected`, esp_netif_handlers.c:35–85](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_netif/esp_netif_handlers.c#L35),
который поднимает netif и запускает DHCP; DISCONNECTED опускает интерфейс.
`clear_default_wifi_handlers` не проверяет результаты отдельных unregister.

[`esp_wifi.h:425–504`](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_wifi/include/esp_wifi.h#L425)
описывает start/stop/connect/disconnect, но не обещает drain esp_event.
[`wifi_init.c:526–545`](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/components/esp_wifi/src/wifi_init.c#L526)
делегирует connect/disconnect внутреннему драйверу. Полный код радио-драйвера
в установленном SDK не доступен как C-исходник (prebuilt библиотеки); нельзя
выдумывать гарантии его внутренних start/stop и RX quiescence.
Локальный [`docs/en/api-guides/wifi.rst:259–314`](https://github.com/espressif/esp-idf/blob/880a203ae603d08a94d06aa01e0d6761958e5e9e/docs/en/api-guides/wifi.rst#L259)
описывает асинхронную цепочку STA → event task → lwIP → IP event.
Текущие 11KV/11R выключены, cfg.failure_retry_cnt остаётся нулём.
Если в будущем включат SDK roaming/внешний reconnect, доказательство
«одна попытка под единственным владельцем» потребуется пересмотреть.

## Сравнение решений

| Решение | Корректность | Отказы/ресурсы/совместимость | Решение |
| --- | --- | --- | --- |
| A: остановка producers + TCPIP fence + event ACK | Возможно при доказанной полной quiescence; один marker недостаточен | Дополнительные callbacks, ACK storage, timeout, обработка ошибок и ownership default loop | Отложено: нет полного доказательства остановки радио/RX/таймеров, HIL отсутствует |
| B: source generation | Правильно только с source-correlated ID | Локальный счётчик дешёв, но неверно маркирует поздние события; публичный payload не даёт ID | Отклонено без изменения источника событий/доказанного барьера |
| C: запрещён новый lifecycle и connect | Не существует второго сеанса, который мог бы принять старый IP | Два bool, без новых задач/таймеров/API; существенно хуже доступность | Выбрано как временное fail-closed ограничение |

## Алгоритм и переходы

`lifecycle_used` устанавливается после успешного netif_new **до attach**,
который уже может публиковать SDK static state даже при ошибке.
Stop выставляет FAULTED после использованного lifecycle, закрывает gate,
далее выполняет прежний проверяемый cleanup. Успех cleanup не снимает latch.
`connect_used` устанавливается **перед** первым вызовом esp_wifi_connect,
даже если он вернёт ошибку. Второй CONNECT от link state machine вызывает
fault/stop до обращения к драйверу. В link state machine изменений нет.

| Состояние/условие | Событие/вызов | Результат |
| --- | --- | --- |
| Чистый boot, нет опубликованного STA | start с валидными параметрами | Одна инициализация, DISABLED до STA_START |
| DISABLED первого запуска | STA_START | WAITING → CONNECTING, первый connect |
| CONNECTING до 30 s | GOT_IP текущего netif | ONLINE + один IP_READY |
| CONNECTING | GOT_IP чужого netif | Отбросить в callback |
| ONLINE | duplicate GOT_IP без изменения | ONLINE, без повторного IP_READY |
| ONLINE | GOT_IP с ip_changed | IP_CHANGED, потребитель закрывает сессии |
| CONNECTING/ONLINE | DISCONNECTED | WAITING; CLOSE_SOCKETS только из ONLINE |
| ONLINE | LOST_IP | WAITING, RESET_LINK + disconnect, потребитель закрывает сессии |
| CONNECTING, 30 s | timeout | WAITING + disconnect, backoff без изменения |
| WAITING | старый GOT_IP / duplicate DISCONNECTED | Не переводить ONLINE, не сдвигать backoff дубликатом |
| WAITING, наступил retry_due | вторая команда CONNECT | FAULTED + stop, второго esp_wifi_connect нет |
| Любой опубликованный lifecycle | stop | gate закрыт, DISABLED + sticky FAULTED, cleanup один раз |
| После stop | старый GOT_IP/LOST_IP/START | gate закрыт, не трогать освобождённые targets |
| После stop/частичной инициализации | start/re-register попытка | INVALID_STATE до аллокаций и SDK calls |
| Любое активное состояние | overflow/ошибка stop/cleanup | FAULTED; при cleanup error сохранить ресурсы и sticky error |
| До публикации (queue/new вернули NULL) | корректный повтор | Разрешён, при исходном контракте SDK и чистом boot |

Доказательство в рамках ownership-контракта: latch никогда не сбрасываются;
service.start не создаёт второй lifecycle; pump не вызывает второй connect.
Все пути потери попытки оставляют link в WAITING либо DISABLED, где GOT_IP
не переводит его в ONLINE. На retry tick poll временно меняет state на
CONNECTING, но owner немедленно выполняет fault/stop до следующего чтения
очереди или уведомления IP_READY. Callback только копирует данные и не
меняет link state. Поэтому старое событие не может создать **новый** ONLINE.

Не доказываются абсолютная свежесть события в первом сеансе, мгновенное
узнавание физического обрыва, корректность внутренних SDK указателей и
поведение при нарушенном ownership. После потери сети FR-01 (восстановление
без reboot) теперь намеренно BLOCKED; сохранение backoff-алгоритма не
означает сохранение автоматического reconnect. Это ограничение C, а не
полноценное исправление непрерывной доступности Wi-Fi.

## Тесты и изменение прежнего oracle

До кода записаны критерии в начале этого документа. T201-C oracle,
который утверждал небезопасный ONLINE как KNOWN_RISK, заменён проверкой
выбранного контракта C: второй start должен быть отвергнут до SDK calls.
Это не доказательство работы restart; restart запрещён. Исторический
репродуктор сохранён в Git `2c1c855` и документе T201-C.
Все прежние init-failure стадии сохранены, но выполняются в отдельных
процессах — тесты не обнуляют production latch. Прежние успешные reconnect
ожидания заменены явно обозначенной блокировкой; pure state-machine
регрессии backoff/recovery сохранены без изменений.

| № задания | Проверка | Фактический результат |
| --- | --- | --- |
| 1 | Старый GOT_IP, другой указатель после stop/start | PASS: restart отвергнут, IP_READY=0; чужой указатель в живом первом сеансе тоже отвергается |
| 2 | Старый GOT_IP, прежний адрес | PASS: restart отвергнут, retained callback не открывает gate |
| 3 | Старый GOT_IP при новой попытке connect | PASS: вторая попытка запрещена; stale до/на/после retry не даёт ONLINE |
| 4 | DISCONNECTED во время DHCP | PASS: WAITING; вторая попытка не вызывается |
| 5 | LOST_IP после stop | PASS: закрытый gate, включая сохранённый callback |
| 6 | duplicate GOT_IP/START/DISCONNECTED | PASS: один connect/IP_READY/CLOSE_SOCKETS |
| 7 | 20 событий в очередь 16 | PASS: overflow fail-closed |
| 8 | esp_wifi_stop error / гипотеза NOT_STARTED | PASS: sticky cleanup error, без повторного stop |
| 9 | Partial clear/unregister/DHCP/deinit | PASS: карантин, без повторных destructors |
| 10 | 1000 start/stop/restart попыток для двух pointer cases | PASS: один lifecycle, одна очистка |
| 11 | unregister + попытка повторной регистрации | PASS: три unregister, новых register нет; ошибки всех трёх регистраций/отмен также покрыты |
| 12 | UAF/double free в host-путях | ASan/UBSan без диагностик; очередь реально malloc/free, lifecycle netif проверяется mock assertions |

Host не моделирует FreeRTOS SMP, реальную SDK очередь, RX или lwIP timers.
Mock netif — статический объект; ASan **не проверяет** его реальное SDK free.
Прямой retained callback после unregister — усиленный adversarial тест gate,
а не утверждение, что SDK вызывает удалённый handler.

## Фактически выполненные проверки

2026-10-30, macOS, Apple Clang 15.0.0, ESP-IDF v5.5.6:

- `T201C_SANITIZERS=1 firmware/esp32s3/tests/host/run_t201c.sh` — 9 сценариев PASS.
- `WIFI_STA_SANITIZERS=1 firmware/esp32s3/tests/host/run_wifi_sta_service.sh` — 25 изолированных сценариев PASS.
- `WIFI_SM_SANITIZERS=1 .../run_wifi_link_state.sh` — PASS, включая 20 000 событий.
- `run_wifi_retry.sh`, `run_snapshot.sh`, `run_default_auth.sh`,
  `RPC2_TEST_SANITIZERS=1 run_rpc2.sh`, `run_https_adapter.sh`, `run.sh`,
  `run_t104d.sh` (все из `firmware/esp32s3/tests/host`) — PASS.
  Намеренные T104 FAIL при fault injection подтверждены соответствующим PASS runner.
- `clang --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror
  -I firmware/esp32s3/main -I firmware/esp32s3/tests/host/wifi_stubs
  firmware/esp32s3/main/wifi_sta_service.c -o /tmp/t201d-service-analysis.plist`
  — exit 0, diagnostics пуст.
- `. ~/esp/esp-idf-v5.5.6/export.sh; idf.py reconfigure build size`
  из `firmware/esp32s3`, PATH с `~/esp/.idf-python311-bin` — exit 0.
  Первая sandbox-попытка reconfigure завершилась PermissionError psutil/sysctl;
  повтор вне sandbox после разрешения завершил все три действия.
- Объект `wifi_sta_service.c.obj` действительно перекомпилирован.
  `.bin` **204720 bytes (0x31fb0)**; size image **204601 bytes** без padding;
  DIRAM **59843 / 341760 bytes**, app partition **80% свободно**.
  Лог сборки `/tmp/t201d-idf-build.log`. Модуль не вызывается из app_main,
  поэтому размер диагностического образа не измеряет runtime STA ресурсы.
- `git diff --check` — PASS. Отдельный code/security проход:
  [T201D review](T201D_STA_EVENT_CORRELATION_REVIEW.md).

## Оставшиеся блокеры и HIL

**Статус T-201-D: офлайн containment выполнен; безопасный restart/reconnect
и production activation BLOCKED. Общая T-201 IN_PROGRESS.**

Для снятия ограничений нужна следующая отдельная работа:

1. На разрешённой тестовой S3 с синтетическими credentials инструментировать
   создание/post/dispatch WIFI/IP, owner pump и TCPIP task; задержать event loop,
   выполнить DHCP/stop гонки и проверить реальный порядок относительно START.
2. Для варианта A доказать остановку всех producers и timers, проверить
   FIFO ACK timeout/queue full и ошибки unregister/stop; при любом сомнении FAULTED.
3. Испытать disconnect во время DHCP, same-IP reconnect, renew/rebind,
   LOST_IP timer после destroy, повторную выдачу netif адреса, partial init/cleanup.
4. Проверить SDK heap integrity, ASan-equivalent heap poisoning, min heap,
   stack, WDT, radio-off, длительные последовательности и power cycle.
5. Отдельно согласовать safe recovery/provisioning; не запускать автоматический
   reboot и не подключать app_main до закрытия блокеров.

Физическая плата, Wi-Fi, Dahua, C3, app_main, SDK, Flash/NVS/eFuse,
Secure Boot/Encryption не изменялись; push/merge не выполнялись.

## Изменённые файлы и Git

- `firmware/esp32s3/main/wifi_sta_service.c`, `.h`: latches и API-контракт C.
- `firmware/esp32s3/tests/host/test_wifi_sta_service.c`: независимые сценарии
  и проверка запрещённого restart/reconnect.
- `firmware/esp32s3/tests/host/run_wifi_sta_service.sh`, `run_t201c.sh`:
  изоляция процессов и запуск новых проверок.
- `firmware/esp32s3/README.md`, `STATUS.md`, `TASKS.md`, `DECISIONS.md`:
  текущие ограничения и результаты.
- Этот отчёт и `docs/T201D_STA_EVENT_CORRELATION_REVIEW.md`.

Основание ветки указано в начале. Итоговый локальный коммит имеет сообщение
`fix(wifi): contain stale IP events by blocking uncorrelated reuse`;
его SHA сообщается в финальном ответе (не записывается внутрь самого коммита).
Без push/merge. Воспроизведение исторического ABA — на исходном `2c1c855`,
новые тесты проверяют containment C, не аппаратную корреляцию.
