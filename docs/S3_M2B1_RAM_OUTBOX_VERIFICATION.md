# S3-M2B-1 — bounded RAM outbox: фактические результаты и review

Дата: 2026-11-03.
Ветка `lab/s3-m2b1-ram-outbox`.
Старт: S3-M2A `c377663`.
Предварительные ТЗ/oracle: `0b2d102`;
реализация и тесты: `78b9665`.

## Подтверждённый объём

В `firmware/esp32s3/main/s3_alert_outbox.{c,h}` создан
single-owner C11 контроллер повторных попыток без heap,
I/O, Flash, NVS, credentials и обращений в сеть.
Он **НЕ создаёт вторую копию очереди** — массив до 128
событий принадлежит прежнему `s3_account_monitor` (M1).

Поведение: IDLE / NOT_READY / READY / WAIT / IN_FLIGHT /
STALLED / EXHAUSTED / FAULT. Одна in-flight операция,
уникальные попытки по ticket, монотонный timestamp,
повтор через 1, 2, 4, 8, 16, 32, 60 секунд;
восемь неудачных попыток -> EXHAUSTED. При отказе
M1 baseline и event не изменяются. Revoke и 15s
stalled не приравниваются к фактическому освобождению
TCP/TLS; только внешняя операция с подтверждённым
`io_retired=true` может завершить ticket и разрешить
повтор или подтверждение Telegram.

Состояние NOT_READY отдельно от IDLE (обнаружено
и исправлено в self-review): неутверждённый baseline
не может маскироваться под пустую очередь.
`app_main` не изменён, не запускает S3-M2B-1.

## Выполненные проверки

| Проверка | Результат |
| --- | --- |
| ТЗ и независимый oracle в Git ДО реализации | PASS |
| `sh firmware/esp32s3/tests/host/run_alert_outbox.sh` | PASS |
| Неверные/stale ticket, ложное success без io_retired | PASS host |
| 15s stalled, revoke и опоздавший success, запрет нового claim | PASS host |
| 8 failures => EXHAUSTED без удаления pending | PASS host |
| Clock rollback, overflow, token exhaustion, внешнее изменение M1 | PASS host fail-closed |
| NOT_READY baseline, blocked M1 != пустая очередь | PASS host |
| 2 события -> baseline commit лишь после обоих ACK | PASS host |
| Интеграция с `s3_tg_send_once`, false/mismatched Bot API reply | PASS mock |
| Независимая матрица 256×256 | PASS: 65 536 patterns, 58 975 success, 6 561 retained |
| ASan + UBSan + Clang static analyzer | PASS |
| 13 host regression runners (S3/M1/M2A/FR01 P6) | PASS, 0 FAIL |
| ESP-IDF v5.5.6 S3 reconfigure/build/size | PASS: .bin 204720 B |
| Проверка ELF наличия runtime symbol | M2B-1 **НЕ связан с app_main**, ожидаемо |
| Git/C3 isolation | C3 исходники не изменялись |
| Реальная ESP32-S3 / Wi-Fi / Dahua / Telegram | NOT RUN |
| Power loss durable recovery | NOT IMPLEMENTED |
| Real TCP/TLS resource retirement | NOT VERIFIED |

## Security / robustness self-review (не внешний аудит)

**P0 / release blocker:** текущая S3 всё ещё без
authentic provisioning, проверенного полного списка Dahua,
шифрованной NVS и настоящего безопасного network owner.
M1 `validated_complete=0` из реального парсера.
Нельзя активировать outbox как production monitor.

**P0 / persistence:** RAM события, failure budget и
baseline исчезают после reset/power cut. Не заявлять,
что этот этап гарантирует сохранность уведомлений после
отключения питания. Следующая часть задачи — схема
защищённого и атомарного persistent outbox с fault
injection; до авторизованного provisioning **без записей
секретов/событий в обычную Flash/NVS**.

**P1 / cancellation:** входной `io_retired` — доверенное
утверждение вызывающего кода. Host mock не подтверждает
shutdown и освобождение реальных socket/TLS/HTTP ресурсов.
Поэтому `s3_alert_outbox_complete` сейчас нельзя
вызывать из небезопасного сетевого callback для допуска
новых соединений. Real owner+SDK/HIL нужны отдельно.

**P1 / availability:** после восьми неудач устройство
остаётся EXHAUSTED и требует будущей явно авторизованной
процедуры восстановления. Нельзя автоматически сбросить
состояние без persistent journal и подтверждения владельца.
Если Telegram недоступен, ещё не полученные snapshot
изменения не могут быть подтверждены M1, значит мониторинг
имеет ограничение доступности; инциденты между снимками
могут быть пропущены. Нужна отдельная persistent outbox
и независимое продолжение snapshot polling.

**P1 / clock:** модель ожидает монотонный
`uint64_t now_ms` в одной эпохе запуска.
Смена эпохи reboot требует восстановительной процедуры;
откат часов запрещает новые попытки.

**P1 / dedup:** позднее HTTP success или ACK loss
после Telegram delivery могут дать дублирующее
уведомление при повторе — exactly-once Telegram не
обещается. Факт `ok=true` означает принятие Bot API,
не прочтение уведомления пользователем.

**P2 / resources:** outbox сам не использует heap,
но M1 pending до 128 alert records плюс два полных
snapshot требуют значительного объёма статической RAM.
Worst-case internal SRAM, задачи Wi-Fi/TLS и heap
на физической S3 пока не профилировались.

**P2 / observable faults:** EXHAUSTED/STALLED/FAULT
обязаны переводить системное состояние в DEGRADED.
Никаких «всё чисто» при заполненной или остановленной
очереди. Telemetry/status integration ещё не сделана.

**P2 / runtime constraints:** фиксированные 15s
в модели не гарантируют, что blocking ESP-IDF I/O
фактически завершится к deadline. Доказать отдельными
instrumented HIL tests.

## Следующий этап

S3-M2B-2 (offline design + tests): выбрать authenticated
provisioning и encrypted NVS backend, спроектировать
atomic committed outbox и независимые fault-injection
tests на каждом write boundary. Только после проверки
power-cut восстановления и TLS cleanup можно связать
app_main с реальной сетью и пробовать read-only Dahua
на утверждённом стенде. Физические действия, прошивка,
eFuse, изменение Dahua требуют отдельного разрешения.
