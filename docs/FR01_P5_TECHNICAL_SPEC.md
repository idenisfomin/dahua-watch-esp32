# Техническое задание FR-01/P5 — FreeRTOS Network Owner Adapter, этап OFFLINE

Дата: 2026-11-03. Основа: deaea5d (FR-01/P4). Ветка: lab/fr01-p5-offline-rtos-owner.
Статус данного документа: зафиксирован до реализации.

## 1. Назначение и границы

Исходное требование PRD.md FR-01: восстановление Wi-Fi без перезагрузки;
ошибка должна быть видна диагностике. FR-07 запрещает ложный ONLINE.
P4 реализует только синхронизированный host-owner P3 freshness + P2 drain.

Цель P5: изолированный экспериментальный FreeRTOS adapter с безопасным
переходом от входящих driver events к сериализованному Network Owner,
ограниченным runtime backoff и проверяемой выдачей *намерений* CONNECT и
CANCEL. Сначала доказать поведение на хосте и компиляцию в тестовом
ESP-IDF target. Не включать в действующую S3/C3-прошивку.

**Не входит в P5 offline:** настоящий повторный esp_wifi_connect(),
переинициализация драйвера или esp_netif, физическое Wi-Fi соединение,
TLS peer validation, Telegram/Dahua RPC, закрытие реальных сокетов,
NVS, перезагрузка, прошивка, eFuse, HIL, доказательство временных
свойств FreeRTOS планировщика. Запрещено снимать production connect_used.

## 2. Проверенные исходные зависимости

- ESP-IDF v5.5.6, git SHA 880a203a, target ESP32-S3.
- В установленном sdkconfig экспериментальной сборки:
  CONFIG_FREERTOS_SUPPORT_STATIC_ALLOCATION=y, tick rate 100 Гц.
- FreeRTOS queue.h: xQueueCreateStatic, xQueueSend(...,0),
  xQueueReceive(...,0). esp_timer.h: esp_timer_get_time().
- P4 p4_coord: P3 lease/deadline и P2 drain/revoke; все методы
  вызываются одним owner, никакой защищённой межпоточной мутации.
- Wi-Fi service исходной прошивки использует 16-slot queue,
  overflow fail-closed и connect_used, который нельзя менять.
- GOT_IP не несёт достоверный attempt epoch; source correlation
  не достигается ни MARK/ACK, ни snapshot.
- P2 cancel ticket не подтверждает освобождение TCP/TLS/RPC.

## 3. Архитектура

Два слоя:
A. Чистый C core p5_owner: включает P4 координатор, backoff и intent
   lifecycle. Единственный владелец вызывает core API. Нет SDK.
B. Изолированный p5_rtos: принимает event hints из producer callbacks
   через статическую FreeRTOS queue вместимостью 16. Producers
   НЕ вызывают P4/P5 core; xQueueSend с нулевым ожиданием.
   При переполнении/неподдерживаемом event sticky atomic overflow,
   после чего owner обрабатывает фатальную ошибку до queued events.
   Queue никогда не удаляется в этом прототипе: lifetime объявлен
   boot-static, callback unregister/quiescence для production
   ещё НЕ ДОКАЗАНЫ. Инициализация только один раз.

### Инварианты

P5-01: events CONNECTED/GOT_IP сами не открывают допуск; P4 proof
        по-прежнему только модельные Boolean / ticket.
P5-02: queued event обрабатывается строго из owner context.
P5-03: полный producer queue или ошибка событий => sticky fault,
        no new CONNECT/admission. Отложенные сообщения не снимают fault.
P5-04: timeout владельца и P4 lease expiry проверяются при каждом pump,
        даже без новых событий; pump не выполняет blocking I/O.
P5-05: reconnect action — только CONNECT_INTENT, никогда SDK-call.
        До соответствующего ACK новое действие CONNECT запрещено.
P5-06: отсутствие ACK за 2 секунды => sticky fault, исключить
        повторное исполнение неопределённой попытки.
P5-07: отказ вызова connect в модели => запрет старого допуска
        и новая попытка лишь после bounded backoff.
P5-08: успешный ACK значит только принятие вызова. Это не
        GOT_IP, NETWORK_VALIDATED или разрешение транспорта.
P5-09: задержка CONNECT: 1/2/4/8/16/32/60 секунд,
        далее не более одного intent в 60 секунд при непрерывных
        ошибках; тайм-аут P3 CONNECTING 30 секунд учитывается.
        После успешной model proof счётчик ошибок сбрасывается,
        но только при завершении подтверждения, не от GOT_IP.
        Backoff — предлагаемая тестовая политика, не production SLA.
P5-10: при P2 DRAINING CANCEL_INTENT имеет приоритет над CONNECT;
        ticket жив до подтверждённого completion, не повторять cancel.
P5-11: при P2 BLOCKED/P3 QUARANTINED никакого автоматического
        восстановления по таймеру; P5 фатален.
P5-12: monotonic time regressions/overflow => fault.
P5-13: никакие файлы production/diagnostic/C3 не меняются;
        FreeRTOS adapter компилируется только experimental target.
P5-14: физическая потеря AP без доставленного события не
        обнаруживается гарантированно; 16-slot queue не доказывает
        bounded dispatch latency; socket retirement — внешнее условие.

## 4. Состояния и действия

P5_OWNER_IDLE: сервис не запрошен; CLOSED.
P5_WAIT_RETRY: запрос есть, ожидание next_due, P4 OFFLINE,
               P2 CLOSED/DRAINED, без активных операций.
P5_CONNECT_OUTSTANDING: CONNECT_INTENT выдан, ACK не получен,
                       deadline +2000ms.
P5_CONNECTING: ACK был успешен, P4 CONNECTING / PROBING;
               ждём внешней проверки, максимум 30000ms для assoc.
P5_ACTIVE: P4 mock PROVEN и P2 OPEN; допускаем только через P4.
P5_DRAIN: P2 DRAINING, выдаём CANCEL_INTENT.
P5_FAULT: sticky, не выдаём CONNECT/admission; никаких reboot.

Действия — возвращаемые структуры, а не вызовы SDK:
NONE, CONNECT_INTENT, CANCEL_INTENT(ticket), FAULT.
На CONNECT_INTENT обязательно последующее наблюдаемое ACK.
На CANCEL_INTENT — отдельный подтверждённый completion после
освобождения ресурсов, которого в P5 нет и который симулируют тесты.
Недоставленный completion => P2 BLOCKED по его deadline.

## 5. Тестирование и критерии

1. Независимый oracle до реализации; RED при отсутствии кода.
2. Positive hints не открывают P4 gate; ACK успех не валидирует сеть.
3. P5 queue overflow до любых queued events приводит к fault.
4. При ровно deadline ACK/lease результат не принимается.
5. Неполученный ACK: sticky fault, без повторного CONNECT.
6. Отказ connect: расписание 1/2/4/8/16/32/60 секунд;
   отсутствие tight loop и переполнений.
7. CANCEL_INTENT выдаётся once per ticket; stale/duplicate completion
   не завершает новую операцию; cleanup failure => BLOCKED.
8. Плохие теги, clock regression, stop/fault, повторный init fail closed.
9. Host ASan/UBSan, Clang analyzer, 10 000+ переходов;
   producer/owner concurrency tests with mutex/atomic simulation.
10. ESP-IDF compile-only build и проверка ELF/compile graph для
    original S3, diagnostics, FR01 experimental.
11. Запись результатов: PASS/FAIL/BLOCKED/NOT RUN,
    отдельный security review и Git commits.
12. Запрещены любые hardware/network/Flash actions.

## 6. Критерий завершения

P5-OFFLINE DONE только для очереди/intent/модельной recovery policy,
если проверки 1–11 реально пройдены. FR-01 остаётся PARTIAL.
Для следующей стадии обязательны адаптер реального
authenticated transport, FreeRTOS task scheduling, SDK Wi-Fi
lifecycle доказательства и HIL на отдельном устройстве.
