# FR-01/P2 — transport drain oracle до реализации

2026-11-02. Условия заданы до drain.c/test_drain.c. Это отдельный subagent-pass,
не независимый внешний аудит и не доказательство свойств SDK.

Контракт: один owner сериализует команды допуска, revoke, cancellation intent,
completion и tick. Модуль не вызывает TCP/TLS/RPC API, не закрывает fd из чужой
задачи, не вызывает reboot. Completion success означает, что владелец операции
уже завершил I/O и освободил ВСЕ её TCP/TLS/RPC resources; это обязанность adapter.
Boolean test proof открытия не является реализацией NETWORK_VALIDATED.

## Ожидаемые исходы

1. После init CLOSED. Без explicit external-proof входа admission запрещён.
2. Open без доказательства запрещён; только модельный proof=true при отсутствии
   живых операций может открыть логический допуск. Источник proof здесь не реализован.
3. Admission линейризуется при записи live slot с уникальным epoch/serial ticket.
   Максимум8 slots; девятый запрос отказан без изменения active count.
4. Revoke линейризуется при смене state с OPEN на DRAINING/ DRAINED.
   Любое admission после этой точки отказано, до точки — учтено в drain.
5. Каждый живой ticket даёт не более одного cancellation intent. Сам intent
   не освобождает slot и не подтверждает остановку операции.
6. Успешный completion matching ticket освобождает ровно один slot. Duplicate,
   stale epoch/serial/slot completion не уменьшает active и не повреждает новый slot.
7. Старый completion после reuse slot в той же epoch и после reopen новой epoch
   не завершает новую операцию. Epoch и serial не переполняются: exhaustion BLOCKED.
8. Completion до revoke, revoke до completion, cancellation перед completion,
   естественное завершение до cancellation: корректный active count и CLOSED gate.
9. DRAINED только при отсутствии active resources. Это необходимое условие
   transport drain, НЕ reboot permit, SDK shutdown proof или validation новой сети.
10. Cleanup failure / cancellation dispatch failure / missing completion /
    deadline (на границе включительно) -> sticky BLOCKED, без reopen/reboot.
11. Late success после timeout не снимает BLOCKED. Повтор revoke не продлевает
    deadline; clock regression или deadline overflow -> BLOCKED.
12. Завершение ровно на deadline считается timeout даже если success доставлен
    в этот момент. Deadline — owner observation time, не время события в SDK.
13. >=10000 контролируемых admit/revoke/complete interleavings, включая две
    producer pthread под mutex как модель owner serialization. TSan проверяет
    только host wrapper; не доказывает FreeRTOS queue/SDK races.

## Предусловия и границы

Реальный adapter должен обеспечить bounded owner queue и её overflow policy,
доставку loss/revoke, bounded время до обработки, cancellation механизм каждой
библиотеки и проверяемый cleanup результат. Отзыв модели происходит при обработке
команды owner, а не мгновенно при физическом обрыве или enqueue callback. Если owner
завис внутри network call, tick не запускается: deadline не прерывает такой вызов.
Без доказательства этих свойств transport integration BLOCKED. Существующий
firmware gate остаётся CLOSED; модельный open не подключается ни к одному сокету.
