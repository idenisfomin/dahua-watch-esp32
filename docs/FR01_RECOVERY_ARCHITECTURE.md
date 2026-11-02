# FR-01 — архитектура и границы доказательства

2026-11-02. Исходный чистый HEAD f2a260c269ec8188c6d743013bdcfe44cbc71e2b,
lab/t201g11-late-wifi-event-guards. Новая ветка lab/fr01-recovery-proof.
ESP-IDF v5.5.6, 880a203ae603d08a94d06aa01e0d6761958e5e9e, дерево SDK чистое.
Этот документ и oracle фиксируются до новой реализации/тестов.

## Решение этапа Architecture & Proof

**Production-алгоритм пока не выбран: необходимые гарантии не установлены.**
Для офлайн-проработки выбран ограниченный coordinator варианта C (reboot),
не вызывающий reboot, Wi-Fi, NVS или transport. Его задача — проверить бюджет,
задержки, crash ordering и fail-closed решение, которые необходимы даже при
будущем доказанном reset boundary. В нём нет NETWORK_VALIDATED или open gate.
Нельзя объявлять этот компонент реализацией FR-01: liveness сети остаётся NOT VERIFIED.

A/B не признаны невозможными вообще; нет достаточного доказательства в
проверенном public API и доступных исходниках. C имеет более сильную границу
для старых software tasks/queues, но пока не полный готовый продукт.

## Подтверждённое состояние проекта

- T201-D latches lifecycle_used/connect_used запрещают reuse в STA service.
  Это предотвращает часть ABA, но нарушает recovery/liveness FR-01.
- Диагностический controller G1.1 допускает operator reconnect, использует
  phase_allows, но snapshot validated не является source provenance. Gate CLOSED.
- В firmware/esp32s3/main/main.c app_main запускает PSRAM/memory tests и явно
  не запускает Wi-Fi/мониторинг. Сборка production target не означает, что STA
  интегрирована в работающее приложение. Arduino C3 — отдельная архитектура.
- T201H отчёт подтверждает один успешный IP snapshot, ACK, DISCONNECT и поздний
  LOST около120s; AP loss/reconnect, runtime heap/stack/WDT не проверены.
  Это документальная HIL evidence прошлого этапа, не повторная аппаратная проверка.
- HTTPS adapter создаёт client для каждой операции и вызывает close/cleanup в
  завершении. Он не имеет callback-driven отмены; результат cleanup игнорируется.
  Нельзя обещать bounded cancellation из одного общего deadline: отдельные SDK
  вызовы могут ждать. RPC session и свежесть snapshot требуют отдельной интеграции.

## SDK evidence (локальные исходники указанного SHA)

Все пути ниже относительно /Users/getapp/esp/esp-idf-v5.5.6.

| Свойство | Файл:строки, функция | Вывод и предел |
|---|---|---|
| GOT payload | components/esp_netif/include/esp_netif_types.h:132–136 ip_event_got_ip_t | netif/IP/changed, нет attempt/DHCP transaction ID |
| Wi-Fi connect/disconnect | components/esp_wifi/src/wifi_init.c:526–545 | Делегирование internal; не доказательство quiescence закрытого driver |
| deinit | wifi_init.c:272–278 | Возврат wifi_deinit_internal; успешный wrapper не сертификат остановки всех publishers |
| public connect | components/esp_wifi/include/esp_wifi.h:474–504 | Один connect API, failure_retry_cnt и application reconnect; не event-source token |
| event publish | components/esp_event/esp_event.c:955–1041 esp_event_post_to | Heap copy payload, enqueue to back; OOM/TIMEOUT; pointer copy не удерживает netif |
| unregister | esp_event.c:887–950 | Удаляет handler/ожидает mutex/deferred cleanup; не flush queued event data |
| default Wi-Fi handlers | components/esp_wifi/src/wifi_default.c:97–142 | CONNECTED/DISCONNECTED берут текущий s_wifi_netifs; поздний event может адресовать новый объект |
| attach/default create | wifi_default.c:361–379,418–425 | Публикует pointer до attach; helper имеет assert/ESP_ERROR_CHECK |
| DHCP start path | components/esp_netif/esp_netif_handlers.c:35–85 | up и dhcpc_start в default handler; может породить IP event после marker |
| lwIP IPC | components/esp_netif/lwip/esp_netif_lwip.c:212–236 | Ожидание TCPIP, не fence независимых Wi-Fi producers |
| DHCP GOT | esp_netif_lwip.c:1435–1502 | Копирует текущий IP, post(...,0); post failure лишь логируется; DHCP restore optional |
| LOST timer | esp_netif_lwip.c:1504–1568 | Таймер TCPIP, lookup активного pointer; самостоятельный post с возможной потерей |
| disconnect down | esp_netif_lwip.c:1860–1911 | DHCP stop/reset адреса/down/linkdown/lost timer; не flush event loop |
| destroy | esp_netif_lwip.c:1030–1059 | Free объектов; void наружный API скрывает IPC result; не уничтожает копии pointer в FIFO |
| DHCP stop | components/lwip/lwip/src/core/ipv4/dhcp.c:1407–1476,1492–1497 | OFF, сброс lease timers, PCB ref; может послать DHCP RELEASE, не глобальный event barrier |
| DHCP wire filtering | dhcp.c:1882–1895,2001–2011 | Проверяет chaddr/xid, создаёт xid через LWIP_RAND или increment; xid не экспортирован в GOT, не collision-free source proof |
| TCP при смене IP | components/lwip/lwip/src/core/tcp.c:2350–2400 | abort подходящих active/bound PCBs при callback netif; не TLS/session cleanup всех клиентов |
| restart dispatch | components/esp_system/esp_system.c:47–63 | Shutdown handlers ДО restart_noos; время каждого не ограничено этим кодом |
| Wi-Fi shutdown handler | components/esp_wifi/src/wifi_default.c:273 | esp_wifi_stop зарегистрирован как shutdown handler; его failure/зависание нельзя скрыть |
| S3 reset | components/esp_system/port/soc/esp32s3/system_internal.c:34–65,72–164 | Wi-Fi/BT reset bits; stall/reset CPUs; RTC WDT включается внутри noos, ПОСЛЕ shutdown handlers |
| startup | components/esp_system/port/cpu_start.c:446–470,954–956 | BSS и RTC BSS очищаются (с исключением deep sleep для RTC); старые tasks/queues не исполняются в новом boot |
| retained record | components/esp_common/include/esp_attr.h:103; components/esp_system/ld/esp32s3/sections.ld.in:92–105 | RTC_NOINIT/NOLOAD, не обещание сохранности при brownout/power loss и не атомарный журнал |

Фактический sdkconfig обоих существующих S3 targets: LOST timer120s,
DHCP_RESTORE_LAST_IP disabled, FREERTOS_SMP disabled. Закрытый driver и Wi-Fi
internal retries не инструментировались. SDK не изменялся; online документация
не заменяет исходники зафиксированной версии.

## Сравнение вариантов

| Вариант | Safety/корреляция | RAM/Flash и сложность | Liveness/решение |
|---|---|---|---|
| A один lifecycle | Нет source ID; ACK+snapshot+пустая очередь недостаточны | Минимум RAM churn/Flash; нужна доказанная producer fence либо source tags от момента создания | Reconnect API есть; строгая безопасность НЕ ДОКАЗАНА |
| B destroy/recreate | Дополнительно pointer ABA, queued copies, partial cleanup/default handlers | Повторные allocation/free; риск UAF/leak, несколько rollback paths | Без полного join producers и lifetime proof отклонён для integration |
| C полный controlled reboot | Реальная граница выполнения старых software tasks/queues при успешном reset; не source token в payload | Все volatile sessions теряются; RTC budget без writes, но power-loss continuity недоказана; NVS имеет wear/секреты | Предпочтительный запасной кандидат, интеграция BLOCKED условиями ниже |

Бюджет восстановления C: не более 6 разрешений CONNECT в одной доверенной
серии запусков; расходовать слот ДО действия. Reboot допускается только после
записи и подтверждения записи бюджета, закрытия gate и завершения владельцами
старых I/O; при ошибке stop/cleanup/persistence → SAFE_OFFLINE. Crash после записи
может потерять слот, но не выдать дополнительный. Missing/corrupt ledger не
обнуляется автоматически. Power-on не является разрешением сбросить бюджет.

Backoff для слотов 1..6: база 5/10/20/40/80/160s, +0..25% jitter; общий cap300s.
Первое подключение также ждёт backoff. Контролируемая RNG sample извне; production
RNG/provisioning ещё нет. Бюджет НЕ пополняется после GOT, ACK или snapshot.
После исчерпания SAFE_OFFLINE: позднее возвращение AP не восстанавливает сеть
без отдельного решения о доверенном пополнении. Это явная цена конечного бюджета,
не unlimited liveness. Более долгие окна требуют надёжных времени/хранилища.

## Инварианты до кода

I1. Positive SDK event не является разрешением transport; source UNKNOWN не
превращается в доказанный epoch при обработке.
I2. В одном boot не более одного расходуемого connect permit; loss/timeout/stop
терминальны для этого boot, поздние positive events его не возобновляют.
I3. Число permits между доверенными provisioning/reset-budget решениями <=6;
GOT/ACK/перезапуск/обрыв питания не сбрасывают ledger автоматически.
I4. До CONNECT требуется durable reservation ACK; ошибка записи/таймаут запрещает
CONNECT и reboot. Не считать bool test ACK реализованной RTC/NVS persistence.
I5. BACKOFF deadlines и budget имеют границы; clock regression/overflow → offline.
I6. Observed loss немедленно отзывает gate в будущем adapter; I/O завершает/закрывает
только его owner. Повторный close и late completion не могут открыть новый gate.
I7. Ни stop/cleanup failure, ни unknown source не маскируются stack recreation.
I8. Тестовый coordinator не вызывает ни SDK, ни транспорт, ни reboot, ни storage.
I9. Ни один существующий production/diagnostic controller не изменяет поведение.

## Автомат целевой архитектуры (не утверждение о реализованной сети)

```mermaid
stateDiagram-v2
    [*] --> BOOT
    BOOT --> SAFE_OFFLINE: invalid ledger / untrusted boot
    BOOT --> RESERVE: trusted ledger and credentials
    RESERVE --> RETRY_WAIT: durable reservation ACK
    RESERVE --> SAFE_OFFLINE: error / timeout
    RETRY_WAIT --> CONNECTING: bounded backoff elapsed, one permit
    CONNECTING --> IP_UNVERIFIED: LINK_UP / GOT observed
    IP_UNVERIFIED --> NETWORK_VALIDATED: provenance + fresh checks + gate proof [BLOCKED]
    CONNECTING --> DISCONNECTED: observed loss / DHCP timeout
    IP_UNVERIFIED --> DISCONNECTED: loss / validation timeout
    NETWORK_VALIDATED --> DISCONNECTED: loss / freshness expired
    DISCONNECTED --> RECOVERING: gate revoked, sessions retired
    RECOVERING --> BOOT: successful full reboot [NOT IMPLEMENTED]
    RECOVERING --> SAFE_OFFLINE: stop / drain / reset failure, budget exhausted
```

В офлайн coordinator состояния: RESERVE, RETRY_WAIT, CONNECTING,
IP_UNVERIFIED, RECOVERING, REBOOT_REQUESTED, SAFE_OFFLINE. CONNECT permit,
request persist/reboot — только результаты функции. NETWORK_VALIDATED намеренно
не достижим без ещё отсутствующего adapter proof. Показать SAFE_OFFLINE как
«восстановленное соединение» запрещено.

## Гонки и пределы доказательства

```text
A: old GOT born -> MARK enqueue/ACK -> connect2 -> old GOT post/dispatch
   same netif / same snapshot -> diagnostic validated=1
   Реальный controller harness должен воспроизвести; gate остаётся CLOSED.
B: old post(pointer P) -> unregister/destroy -> allocate P -> current handler
   Pointer equality/новая регистрация не несут источник.
C: old GOT queued -> revoke -> reserve consumed -> successful FULL RESET
   -> new event loop/TCPIP/driver -> one connect in fresh boot
   Старый software callback не выполняется при выполнении reset preconditions.
   Старый пакет от AP/сети не является старым callback; DHCP xid не source proof.
Crash: persist consumed=N+1 -> reset before connect -> next boot consumes N+2
   слот потерян безопасно. Обратный порядок connect->persist опасен.
```

Условное доказательство C относится ТОЛЬКО к старым software events между boot:
после остановки/reset обоих CPU и новой инициализации execution roots старые
producers больше не исполняются. Нельзя заменить реальный reset очисткой локального
controller struct. Без reset adapter, доказательства boot ownership, полного
пути shutdown и политики credentials это предпосылка, не готовая гарантия.
Скрытый loss event внутри SDK может задержать обнаружение потери; snapshot является
срезом с TOCTOU. Никакой алгоритм не обещает мгновенный отклик на физический обрыв.

NETWORK_VALIDATED из стандартного непроверенного GOT в этой работе не разрешается.
Для A/B нужен vendor-supported источник/барьер всей цепочки; для C дополнительно:
1. Подтверждённый reset/shutdown/WDT путь и отсутствие retained event pointers.
2. Restart-safe credentials без утечек/самовольного хранения в NVS. Сейчас
   diagnostic ввод RAM-only, поэтому автоматически переподключиться после reboot
   ему не к чему. Шить секреты или добавлять NVS без решения нельзя.
3. Проверенный crash-safe ledger, reset reasons, policy brownout/power loss.
4. Concurrent admission/revoke/cancel для FreeRTOS; реальные socket/session owners.
5. Доказанная validation policy и HIL с AP loss/recovery. Сервисный TLS probe не
   заменяет DHCP provenance, а требует отдельного узкого допуска транспорта.

Потеря мониторинга во время reboot реальна. Volatile события Dahua/outbox могут
быть потеряны; нужны отдельные cursor/reconciliation и политика bounded persistent
outbox/wear. Перезагрузка не подтверждает доступность Dahua/Telegram/интернета.
