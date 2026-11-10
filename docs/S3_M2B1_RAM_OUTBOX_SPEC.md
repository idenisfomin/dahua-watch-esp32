# S3-M2B-1: очередь отправки — bounded retry scheduler (ТЗ до кода)

Дата: 2026-11-03. База: branch lab/s3-m2-telegram-ack-contract,
HEAD c377663. Ветка: lab/s3-m2b1-ram-outbox.

## Исходные факты

- S3-M1 уже хранит до 128 pending событий в RAM и блокирует
  замену снимка, пока ACK не получены. Дублировать события
  в отдельной очереди опасно для согласованности.
- S3-M2A умеет проверять Bot API JSON и делать ACK.
  До live network-owner и secure provisioning runtime не включён.
- Нет защищённого persistent store. Этап **НЕ** обещает
  сохранение событий после power loss и не пишет в Flash/NVS.
- `app_main` пока выполняет PSRAM диагностику, ни один
  сетевой компонент в ней не запускается.

## Цель

Реализовать чистый C11 single-owner диспетчер поверх существующей
S3-M1 очереди. Он должен предотвращать потерю событий при
ошибках отправки, ограничивать частоту повторов и количество
попыток, не принимать late/stale подтверждения и не
предполагать, что CANCEL == TCP/TLS retired. Эта реализация —
только RAM/offline, без реального транспорта, секрета или Flash.

## Состояния и переходы

- IDLE — нет M1 pending.
- READY — событие готово к отправке. claim() выдаёт
  уникальный ticket (по отправке), token текущего события,
  копию события и переводит в IN_FLIGHT.
- IN_FLIGHT — только владелец ресурса может вызвать
  complete() после реального завершения I/O и cleanup.
- WAIT — failed attempt; backoff 1/2/4/8/16/32/60 s
  (насыщающийся), не выдавать claim до due.
- EXHAUSTED — 8 неуспешных попыток, terminal STOP,
  M1 pending сохраняется, baseline НЕ обновляется;
  необходима будущая авторизованная recovery процедура.
- STALLED — IN_FLIGHT старше 15s (метрика наблюдения),
  ticket revoked; *нельзя* ретраить, пока не было
  реального retire ACK от owning transport.
- FAULT — обнаружен некорректный порядок token, нелинейный
  clock, переполнение ticket/counter, сторонняя модификация
  M1 во время IN_FLIGHT. Fail closed.

## Инварианты

1. Если нет валидного pending, никакого claim.
2. Ровно один in-flight ticket. Новый claim до complete
   с io_retired=true НЕ допускается, даже после revoke/timeout.
3. complete с неверным ticket, event token, без io_retired,
   или после revoke не вызывает M1 ACK.
4. Только `delivered=true` **и** matching ticket/event **и**
   действительный io_retired=true **без revoke**
   может инициировать ACK S3-M1.
5. failed delivery оставляет pending/baseline; ограниченный
   backoff не зависит от сетевой доступности.
6. После 8 failed attempts — EXHAUSTED (не терять pending,
   не выдавать ложное "всё хорошо" и не делать 9-й send).
7. Если clock движется назад — terminal FAULT.
   При приближении UINT64_MAX и overflow — fail closed.
8. Токены новой операции монотонны без wrap;
   поздние completion не могут подтвердить другую операцию.
9. Завершение предыдущего события сбрасывает failure budget
   для следующего. Успех последнего M1 ACK переводит
   baseline в candidate по уже существующему контракту.
10. Не хранить credentials, token Telegram и body в outbox.
    Только `s3_account_alert_t` из M1; owner task only.
11. `io_retired=true` — **обязанность реального сетевого
    адаптера**, которой на этапе M2B-1 ещё нет. Модельный
    Boolean теста сам по себе не доказывает освобождение TLS.
12. Повтор после неопределённого результата может дублировать
    сообщение в Telegram (at-least-once попытки, без exactly-once).

## Отдельный независимый oracle

- NONE -> claim refused.
- Одно ADDED -> claim READY, повторный claim refused.
- Без реального io_retired нельзя ACK даже при delivered=true.
- Failed completion -> WAIT due 1s; до due claim refused,
  ровно в due claim accepted. 2s/4s/.../60s caps.
- Wrong/stale ticket completion -> no ACK, no state mutation.
- revoke -> success completion не ACK, retries только после
  io_retired=true; если не retired — STALLED.
- 15s без завершения -> STALLED и дальнейшая блокировка.
- 8 failures -> EXHAUSTED и baseline count unchanged.
- 2 M1 events -> после первого valid success второе получает
  новый ticket/failure budget; baseline commit после второго.
- Clock regression, ticket exhaustion -> FAULT, pending intact.
- Overflow baseline/invalid completeness остаются ответственностью
  M1: outbox не обходит M1 guard.
- Model negative fake send + failed Bot API verify => no ack;
  valid verified send + matching ticket => ACK.
- Simulated reboot/re-init теряет RAM retries и pending:
  не отмечать durable recovery PASS.

## Проверки и ограничения

- Перед реализацией: зафиксировать это ТЗ/oracle в Git.
- Host C11 ASan/UBSan, Clang Analyzer, deterministic/exhaustive
  state enumeration, negative failure injection, existing M1/M2A
  regressions. ESP-IDF v5.5.6 compile-only build/size.
- Убедиться, что C3, S3 app_main, устройства, Wi-Fi,
  Dahua/Telegram/Flash не затронуты.
- Строго НЕ делать NVS write, plain serial provisioning,
  аппаратное прошивание или реальные сетевые команды.
- Режим производства BLOCKED до authenticated provisioning,
  durable encrypted outbox, real I/O retirement,
  source validation и Wi-Fi no-reboot HIL.
