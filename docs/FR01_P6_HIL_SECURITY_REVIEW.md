# FR-01/P6-HIL — отдельный code/security review

Дата: 2026-11-03. Объект: `850e88c` и результаты
`docs/FR01_P6_HIL_VERIFICATION.md`. Самопроверка разработчика,
**не независимый внешний аудит**.

## Проверенный код и границы

- `experiments/fr01/p6/task_adapter.{c,h}`:
  однонаправленная owner-only запись измерений через
  `atomic_uint_fast32_t`; `p6_task_metrics_note` не
  изменяет разрешение сетевых операций.
- `experiments/fr01/p6/hil/main/main.c`:
  вызывает настоящую `p6_task_start`, читает только
  атомарную телеметрию, не вызывает Wi-Fi/TLS/RPC/NVS/OTA.
- `experiments/fr01/p6/tests/test_task_start.c`:
  проверяет 100/250/251ms, монотонность max gap, minimum HWM,
  sticky fault observation, duplicate start, task create failure.
- Продуктовые targets и C3 не менялись. HIL task symbols
  `app_main`, `p6_owner_task`, `p6_task_start`,
  `p6_task_metrics_note` видны в экспериментальном ELF.

## Выявленные ограничения

| Severity | Наблюдение | Последствие | Критерий закрытия |
|---|---|---|---|
| P1 | Task wakeup 100ms подтверждён только 12-секундным idle window | Нельзя обещать 250ms под сетевой нагрузкой, flash/interrupt stalls, priority inversion или WDT | Долгий стресс HIL с контрпримером >250ms и телеметрией |
| P1 | Нет настоящего cancel-safe TCP/TLS/RPC executor; P6 model tickets — mock | Нельзя объявлять transport drained, ONLINE или восстановление Wi-Fi | Owner of real fd/TLS/RPC, actual cleanup ACK и ASan/HIL сценарии |
| P1 | P5 queue overflow и новые I/O допуски не линеаризованы | В будущей сети возможен устаревший допуск между owner poll и executor | Atomic fail-closed transport permit и concurrency/fault injection |
| P1 | На рабочей плате HIL временно заменяет мониторинг | Отсутствие мониторинга на время теста; при сбое Mac/power может потребоваться ручной rollback | Отдельная жертвенная S3, доказанная recovery процедура |
| P2 | Атомарные метрики независимы по полям, не единый snapshot | Между чтениями счётчики могут измениться; это наблюдение, не security gate | Sequence-numbered snapshot при необходимости агрегатной согласованности |
| P2 | Heap values не удержаны парсером одноразового HIL | Нет доказательства отсутствия утечек памяти | Независимое bounded telemetry capture с сравнимыми series |
| P2 | Boot metadata совпала с заводской прошивкой после verify-flash | Не доказана фактическая отправка Telegram и корректное чтение Dahua после восстановления | Неразрушающий end-to-end check владельцем |
| P2 | USB UART/esptool вызывает reset; связь причинности reset markers ограничена | Не выводить по единичному потоку uptime и отсутствие неожиданной перезагрузки | Контролируемый UART + reset counter, без влияния на рабочий монитор |

## Фактически выполненные проверки

Host P1–P6 regression + P6 ASan/UBSan/Clang,
ESP-IDF v5.5.6 два экспериментальных build/size и
compile graph isolation — PASS. На устройстве:
app-only HIL write/verify PASS; 12 samples/121 wakeups,
max observed gap 100ms, 3332 bytes min free stack,
0 P6 faults. Factory rollback write/verify PASS,
partition table verify PASS, исходная UART app identity PASS.
P6HIL telemetry/capture содержит только агрегированные
технические показатели; сырые UART production-строки
не записывались в Git и не публиковались.

## Решение review

**Принять как ограниченную offline+idle HIL validation P6.**
**Не принимать как готовый production FR-01**.
Не переносить на рабочую S3 без отдельного сетевого
executor и испытаний AP off/on, фактического освобождения
ресурсов, end-to-end аутентификации и полноценного
проверенного workflow восстановления и оповещения.
