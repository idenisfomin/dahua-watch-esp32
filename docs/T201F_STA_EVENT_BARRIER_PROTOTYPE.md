# T-201-F — изолированный барьер: эксперимент и контрпример

2026-10-31. Основание 8aff064d923f4ed0c97002c1d4081e9e9bf093f6.
SDK v5.5.6 / 880a203ae603d08a94d06aa01e0d6761958e5e9e.
Production STA, app_main, C3, SDK и транспорт не изменены.
Предыдущие исследования: T201B_STA_INIT_RECOVERY.md,
T201D_STA_EVENT_CORRELATION.md, T201E_STA_SAFE_RECONNECT.md.
Oracle записан перед реализацией в tests/barrier/ORACLE.md.

## Подтверждённые границы SDK

Номера относительно установленного /Users/getapp/esp/esp-idf-v5.5.6.

| Граница | Контекст, порядок, отказ и lifetime | Источник |
| --- | --- | --- |
| Driver → Wi-Fi post | Точный внутренний producer/context и момент прекращения публикаций закрытого driver не установлены. Wrapper не доказывает quiescence | components/esp_wifi/src/wifi_init.c:526–545 connect/disconnect; include/esp_wifi.h:425–504 start/stop/connect |
| Post → event FIFO | Payload копируется при post; OOM возвращает NO_MEM, queue full TIMEOUT. Порядок enqueue, не рождения. Копия указателя не удерживает netif | components/esp_event/esp_event.c:955–1040 esp_event_post_to |
| FIFO → default handlers | Event task извлекает запись, берёт mutex, выбирает текущие handlers; unregister ждёт callback из отдельной owner task, не удаляет очередь | esp_event.c:642–740 esp_event_loop_run; 887–950 unregister |
| Wi-Fi handler → netif | CONNECTED/DISCONNECTED используют текущий static netif; late Wi-Fi event не имеет нашего source epoch | components/esp_wifi/src/wifi_default.c:80–148 |
| netif → TCPIP | IPC синхронно ждёт callback либо core lock; не fence радио/event task. Не все ожидания bounded | components/esp_netif/lwip/esp_netif_lwip.c:212–236; components/lwip/lwip/src/api/tcpip.c:442–468 |
| CONNECTED → DHCP | up, затем dhcpc_start при DHCP_INIT | components/esp_netif/esp_netif_handlers.c:35–85 |
| DISCONNECTED → down | dhcp_stop, DHCP_INIT, reset IPv4, link down, lost timer | esp_netif_lwip.c:1860–1911 |
| DHCP → GOT_IP | TCPIP callback; сравнение текущего адреса, copy IP info и post. Post failure лишь логируется | esp_netif_lwip.c:1435–1499 esp_netif_internal_dhcpc_cb |
| Lease → адрес | bind устанавливает lease/T1/T2 и netif_set_addr; renew/rebind отдельные пути | lwip/src/core/ipv4/dhcp.c:1161–1337 |
| Timer → LOST_IP | TCPIP timer, может сработать позже marker; проверяет активность указателя, затем post | esp_netif_lwip.c:1503–1569 |
| Destroy | Освобождает netif; void API скрывает IPC результат; очередь событий не очищает | esp_netif_lwip.c:1030–1059 |
| App callback → queue → worker | Callback nonblocking, queue 16; overflow sticky. Worker сериализует автомат. Нет source epoch. Инвалидация сейчас в worker, не физически мгновенная | firmware/esp32s3/main/wifi_sta_service.c:77–116, 292–359 |

Полное завершение driver producers неизвестно. DHCP stop и unregister имеют
локальные гарантии, но не являются общим сертификатом остановки всей цепочки.
Default handler способен породить IP event за уже поставленным marker.

## Экспериментальная архитектура

Модель на C11, вне production CMake. Два bounded массива: pending[32], FIFO[16].
Metadata born/posted/delivered, producer, source epoch, netif-token и IP.
Epoch фиксируется create(), никогда не назначается при dispatch.
Metadata — инструмент исследования, не существующий ESP-IDF контракт.
События могут ждать в pending, затем отдельно enqueue и dispatch.
set now через tick управляет deadline; ID producer диагностический, не имитация
реальных FreeRTOS задач. Типы ошибок API сведены к bool результата.

```text
CONNECTING --current GOT--> ONLINE
ONLINE/CONNECTING --loss--> BARRIER_WAIT (gate closed)
BARRIER_WAIT --settle + ACK + no operations + deadline valid--> ALLOWED
ALLOWED --> CONNECTING (epoch increment, optional lifecycle recreation)
Any --observed error / timeout / unknown provenance--> FAULTED
```

settle требует пустые pending/FIFO и завершённые transport operations.
В модели quiet запрещает публикации до нового connect; DHCP stop успех обязателен.
В сильном кандидате старые source-tagged события после reconnect отбрасываются.
Это сочетание quiescence и source correlation, а не доказательство marker alone.
Режим recreate увеличивает lifecycle counter, но не моделирует реальное
освобождение SDK netif. Поэтому lifetime SDK остаётся BLOCKED.

## Фактическая трасса и отказ слабого решения

Вывод runner:

    COUNTEREXAMPLE marker-only: create GOT(epoch=1) -> ACK -> connect(2) -> post old GOT -> FALSE ONLINE

Слабая модель не читает epoch, как текущий публичный IP payload SDK.
Это допустимая модель delayed producer; аппаратная достижимость данного
расписания не установлена. Assertion требует воспроизвести нарушение.
Процесс теста успешен, но **safety marker-only = FAIL**.

Сильная модель: 1500 recoveries одного lifecycle и 1500 с recreation counter,
более 30000 доставленных событий; same pointer/IP, stale GOT/LOST, duplicate
CONNECTED/GOT/disconnect, held transport operation. Реально возвращается ONLINE
с новой epoch. Это liveness модели, не запрет, выданный за reconnect.

## Инварианты и пределы доказательства

INV-01/08: source-tagged старый IP отбрасывается; untagged fault. Истинность
source provenance предполагается, публичным SDK не предоставлена.
INV-02/03: reconnect проверяет quiet/DHCP/ACK/pending/queue/operations/deadline.
INV-04: loss закрывает gate до следующей admission в сериализованной модели;
уже начатая operation удерживает recovery до finish. Реальная отмена I/O отсутствует.
INV-05: duplicate loss не вызывает второй close; duplicate IP не открывает новую сессию.
INV-06: наблюдаемая ошибка post блокирует. Ненаблюдаемая потеря SDK события
НЕ обнаруживается сразу; readiness lease ограничивает время доверия 100 ticks.
INV-07: callback-модель не ждёт; нет блокирующих SDK calls в prototype.
INV-09: статические очереди, deadline 50 и lease 100; pending overflow — assert
тестового harness, не production OOM handler. uint64 rollover не моделируется.
INV-10: production diff отсутствует.

## Transport gate: дизайн и незакрытые вопросы

atomic_bool gate является latch запрета, не полным concurrent admission protocol.
begin/finish модели owner-serialized. При настоящей конкуренции read gate →
increment operations может пересечься с close: **этот протокол нельзя переносить
в production как есть**. Следующий прототип должен использовать единый атомарный
state+epoch+inflight либо owner command queue с повторной проверкой epoch перед
I/O. Callback только закрывает latch; worker отменяет/завершает I/O bounded
deadline, уничтожает сессию один раз и отвергает поздний completion старой epoch.
Требуется pthread/TSan или explicit scheduler проверка каждого interleaving.

Нельзя обещать bound от физического обрыва до SDK event. В модели gate закрыт
при dispatch loss; в реальном дизайне — при app callback, до bounded app queue.
Lease истекает fail-closed, но не обнаруживает физическую потерю в интервале.
get_ip_info/ap_info могут быть независимыми диагностическими snapshot, однако
не source correlation и не гарантия готовности Dahua/DNS/Telegram.
RPC2/HTTPS не изменены.

## Матрица 24 требований

| № | Статус и фактически проверенное |
| --- | --- |
| 1–3 | PASS model: first IP, loss during connecting/online |
| 4–5 | PASS strong / FAIL weak: delayed stale IP before/after reconnect |
| 6–7 | PASS: одинаковые netif-token и IPv4 |
| 8 | BLOCKED: отдельный сценарий изменения адреса в F не добавлен; T201-E service regression ip_changed проходит |
| 9 | PASS для CONNECTED/GOT/DISCONNECTED и stale LOST; полный duplicate LOST schedule не выделен |
| 10 | PASS модель: раздельные create/post/dispatch; реальный scheduler BLOCKED |
| 11–12 | FAIL marker-only, PASS обнаружение нарушения quiet и source filtering; реальные producers BLOCKED |
| 13–15 | PASS generic failure paths settle/reconnect; отдельные SDK call-order mocks BLOCKED |
| 16–17 | PASS observed post error, FIFO overflow; скрытый SDK post OOM BLOCKED |
| 18–19 | PASS ACK absence, deadline 49/50 |
| 20 | PASS abstract settle failure; реальные destructors не моделируются |
| 21–22 | PASS >30000 events, 3000 successful recoveries |
| 23 | ASan/UBSan PASS статических массивов; heap SDK/free/UAF BLOCKED |
| 24 | PASS lease 99/100, old epoch filtering; настоящий concurrent transport BLOCKED |

Registration failure соответствует generic fault, но отдельной регистрации
handlers в модели нет. Это пробел покрытия, не результат реального lifecycle.

## Оценка

Safety: условная для tagged model; marker-only отвергнут. Liveness: модель
восстанавливается. Fault tolerance: наблюдаемые ошибки fail-closed, скрытые ошибки
не гарантированно распознаны. Resources: фиксированная память модели, нет задач
и heap; SDK lifetime не подтверждён. SDK compatibility: source metadata/quiet
сертификат отсутствуют, готового публичного адаптера нет. Hardware uncertainty:
планирование, закрытый driver, RX, DHCP timers, OOM и отмена I/O.

## Точный следующий этап и HIL

Сначала дополнить host-модель concurrent transport scheduler, отдельными producer
revocation acknowledgements, регистрациями и динамическими lifetime fixtures;
закрыть BLOCKED строки, не включать production reconnect.
После отдельного разрешения: изолированная AP/S3 и отдельный diagnostic target,
синтетические credentials в RAM, SDK instrumentation только в копии.
Трассировать create/post/dispatch, task/core, operation/attempt и timer IDs.
Удержать GOT_IP producer до ACK и до connect, отключить AP в DHCP/ONLINE,
проверить same/new lease и LOST timer. Инжектировать post OOM/full, ACK loss,
stop/DHCP/cleanup ошибки. Проверить 1000 recoveries, heap poisoning, stack/WDT,
закрытие сокетов и отказ старых completion. Отсутствие нарушения в N прогонах
не заменяет доказательства quiescence каждого источника.


## Фактически выполненные команды

Из корня проекта:
- `sh firmware/esp32s3/tests/host/run_t201f.sh`: ASan/UBSan + Clang Analyzer,
  exit 0; counterexample подтверждён, strong model assertions PASS.
- `T201C_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_t201c.sh`: exit 0.
- `WIFI_STA_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_sta_service.sh`: exit 0.
- `WIFI_SM_SANITIZERS=1 sh firmware/esp32s3/tests/host/run_wifi_link_state.sh`: exit 0.
- `RPC2_TEST_SANITIZERS=1 sh firmware/esp32s3/tests/host/<runner>.sh`:
  run_wifi_retry, run_rpc2, run_https_adapter, run_snapshot, run_default_auth,
  run, run_t104d — все exit 0 (последовательность с set -e).
- `idf.py reconfigure build size` после export.sh из firmware/esp32s3: exit 0;
  image 204601 bytes, bin 204720, DIRAM 59843. Это сборка production,
  она не включает experimental model.c и не доказывает его работу на S3.
- `git diff --check`: exit 0. SDK git status пуст.
Логи /tmp/t201f-tests.log, /tmp/t201f-build.log.
