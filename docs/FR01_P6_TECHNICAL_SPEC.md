# Техническое задание FR-01/P6: periodic Network Owner and mock I/O lifecycle

Дата 2026-11-03. База P5: 74f2f03. ESP-IDF v5.5.6 (880a203a).
ТЗ и независимый oracle фиксируются ДО реализации.

## Цель

PRD FR-01 требует восстановления Wi-Fi без reboot; FR-07 запрещает
ложный ONLINE. P5 реализует только очередь hints и намерения
CONNECT/CANCEL. P6 offline должен:
1. Компилировать настоящий FreeRTOS owner task, статический TCB/stack,
   периодический wakeup через xTaskDelayUntil (или аналог SDK).
2. Добавить pure-C safety clock: после позднего wakeup запретить новые
   операции; без обещания жёсткой гарантии реального планировщика.
3. Моделировать ресурсные tickets: отмена != подтверждённое закрытие.
4. Проверить host-ошибки, конкурентные producer hints, SDK compilation,
   build/ELF isolation, регрессии, security review.

НЕТ: real esp_wifi_connect, открытие сокетов, TLS, RPC, NVS, eFuse,
Flash, hardware, HIL, изменение production/diagnostic/C3 и reboot.
connect_used в production не изменяется.

## Подтверждённый SDK

По локальному ESP-IDF 5.5.6 и справочнику Espressif release-v5.5:
FreeRTOS xTaskCreateStatic, xTaskDelayUntil, esp_timer_get_time;
в IDF размер стека при создании задачи выражается в БАЙТАХ.
В экспериментальном sdkconfig: CONFIG_FREERTOS_HZ=100, static
allocation включена. Из этого не следует WCET/priority guarantee.
Task stack плановый 4096 bytes, 100 ms period (10 ticks), priority 2,
статические TCB и память task, boot-long lifetime. Stack HWM
на физической плате не проверен.

## Contract

P6 runtime содержит P5 bridge и массив 8 model resources. Только
один owner вызывает все P5/P4 и P6 методы; producers вызывают
только P5 queue-post из task context, не ISR. P6 step сначала
проверяет monotonic time и gap между наблюдаемыми пробуждениями:
100/250 ms допустимы, gap >250 ms (включая 251) -> sticky fatal.
Это обнаружение ПОСЛЕ просрочки, не её предотвращение.

Протокол model resource:
FREE -> LIVE, только после p5_admit ticket;
LIVE -> CANCEL_SENT при matching CANCEL_INTENT, active сохраняется;
LIVE/CANCEL_SENT -> FREE лишь после точного ticket и explicit
released=true, после чего p5_complete(...,true).
released=false -> p5_complete(...,false) и BLOCKED. Duplicate/stale
ticket игнорируются. Не вводить реальные fd/socket и не считать
Boolean доказательством физического release.

Task loop не вызывает Wi-Fi/TLS. При неожиданном CONNECT/CANCEL
без реального executor: fail closed, никаких сетевых действий.
Task в экспериментальном compile-only main НЕ запускается.
No stop/delete/re-init API до доказанной callback quiescence.

## Инварианты

P6-01: hints/GOT_IP не открывают реальный gate.
P6-02: gap ==250 допускается; >250 -> sticky fault до intent.
P6-03: time regression / overflow -> fault.
P6-04: queue overflow => fault при следующем observation;
        publication after check NOT linearized (unresolved race).
P6-05: cancel не означает release; unconfirmed ticket remains active.
P6-06: stale/duplicate ticket never retires new resource.
P6-07: failed cleanup or missed completion => sticky BLOCKED.
P6-08: task create failure or duplicate start => terminal fault;
        no retry in current lifetime.
P6-09: no production SDK networking or hardware actions.
P6-10: real deadline/stack usage and owner dispatch latency NOT VERIFIED.

## Приёмка

1. Документ и независимый oracle в коммите до кода.
2. Host RED до реализации; ASan/UBSan, Clang Analyzer, bounded
   transition permutations и controlled failure tests.
3. ESP-IDF compile-only task code with real FreeRTOS headers,
   stack/TCB; task never started in this development stage.
4. Mutant test deliberately disabling gap guard must fail.
5. Build ELF/graph isolation and P1-P5 regressions PASS.
6. Review actual changes, risks, record outcomes/unknowns in
   STATUS/TASKS/DECISIONS, no firmware flash or push.

DONE относится только к offline P6. FR-01 остаётся PARTIAL.
