# FR-01/P2 — долгосрочные recovery contracts

2026-11-02. База6489edf468f3b435eca2fb138509cf3019c2a3d5,
чистая lab/fr01-recovery-proof; рабочая lab/fr01-p2-recovery-contracts.
Статус: библиотечные контракты проверены офлайн, FR-01 остаётся PARTIAL.

## Решение и поправка к прежнему этапу

Проверены все FR01_RECOVERY_* и текущий код. Пожизненный шестислотовый бюджет
P1 не обеспечивает восстановление после длительного отсутствия AP. Он сохранён
как исторический эксперимент со своим неизменным oracle; P2 реализован отдельно
в experiments/fr01/p2, без замены production/diagnostic контроллеров.

PRD.md:25 требует восстановления **без перезагрузки**. Исследуемый reboot —
только запасная архитектура, не выполнение этого критерия. Для A/B по-прежнему
нужен доказанный source/barrier; NETWORK_VALIDATED не реализован.

В P2 выбран медленный возобновляемый режим: один слот попытки после30min
непрерывного monotonic uptime от инициализации в каждом настоящем boot,
с неотрицательным jitter0..5min. Никакие сохранённые timestamps, GOT, ACK или
сброс питания не сокращают этот период. Fast budget не пополняется автоматически;
после шестой неудачи новые slow slots продолжают появляться. Saturated failures6
— диагностический признак, не пожизненный запрет. Цена — длительная пауза
мониторинга; это консервативная policy эксперимента, не утверждённый product SLA.

Модуль выдаёт максимум один permit на boot. Следующий cycle требует нового
реального boot при исправном reset adapter; повторное создание struct не равно
reset. В непрерывной серии успешных resets/boots не более примерно48 reservations
в сутки,17520 в год при минимальном interval. Это blob updates, НЕ Flash erase
cycles и НЕ доказанный срок службы Flash. Power-off время не учитывается; частые
power losses могут отложить permit бесконечно, что является условием liveness.

```mermaid
stateDiagram-v2
    [*] --> LOAD
    LOAD --> MAINTENANCE_FAULT: нет валидного ledger / неизвестная schema
    LOAD --> COOLDOWN: валидный ledger
    COOLDOWN --> RESERVING: 30min+jitter непрерывного uptime
    RESERVING --> ONE_PERMIT: success+readback до deadline
    RESERVING --> MAINTENANCE_FAULT: error / mismatch / timeout
    ONE_PERMIT --> NEXT_BOOT: только будущий доказанный executor
    NEXT_BOOT --> LOAD
```

Это диаграмма разрешения попыток, не сетевой автомат. В библиотеке нет GOT/IP
state, SDK calls или transport open от permit. При AP outage истекает cooldown;
целевой coordinator может продолжить только при исправных storage/config,
отозванном gate, завершённых ресурсах и доказанном reset/attempt execution.
Отсутствующий AP не превращается в permanent FAULT. Storage corruption, cleanup
error и unknown SDK state — отдельные maintenance faults: repair/reprovision и
контролируемый новый boot; таймер, AP return и событие IP их не снимают.
Неверные credentials требуют отдельной исправленной конфигурации, не ledger refill.

## Ledger контракт

32-byte little-endian record: magic/version,64-bit reservation sequence,
saturated failures0..6, нулевые reserved bytes, CRC32. Sequence НЕ source epoch
Wi-Fi и НЕ аппаратный anti-rollback counter. Sequence exhaustion → maintenance.

p2_load рассматривает две32-byte копии host journal: одна valid достаточна;
при двух valid требуются одинаковые bytes/sequence либо соседние generations.
Выбирается наиболее новая. Конфликт/gap/две invalid → load failure. При tear
новой записи прежняя valid остаётся допустимым pre-commit исходом. Даже rollback
на старую valid копию НЕ сокращает обязательную30min паузу следующего boot.
Именно cooldown, а не checksum/generation, защищает rate limit при таком replay.
CRC и этот journal НЕ аутентифицируют данные и не обнаруживают все откаты.

p2_retry_poll на deadline выдаёт STORE, заранее готовит sequence+1, запускает
ACK deadline2s. Permit выдаётся один раз только после backend success и точного
readback candidate, строго до deadline. Backend error может означать, что новая
запись уже сохранилась: permit всё равно не выдаётся. Crash до ACK допускает
старый/new валидный ledger следующего boot с полной паузой. Нет background retry
storage и нет erase/init для «починки» NVS.

Host two-slot journal — модель backend contract, **не внутренняя NVS layout**.
Для возможного backend выбран один versioned NVS blob, не несколько keys.
Устройство/NVS backend не включены: сначала SDK recovery tests и power-cut HIL.
Readback означает текущую видимость, не доказательство brownout durability.
Подробности NVS/RTC/FS/credentials и source references:
[SDK storage/restart research](FR01_P2_SDK_STORAGE_RESTART.md).

## Transport drain контракт

Фиксированные8 slots, один сериализующий owner, ticket=(epoch,serial,slot).
Zero-init требуется один раз. Epoch/serial не wrap; exhaustion → BLOCKED.

| Операция | Точка линеаризации / обязательство |
|---|---|
| Open модели | Owner проверяет внешний proof и отсутствие active; увеличивает epoch. Bool не реализует NETWORK_VALIDATED |
| Admission | Запись live slot+serial и active++ внутри одной owner операции |
| Revoke | Переход OPEN→DRAINING до выдачи cancellation intents; новые admission запрещены |
| Cancel intent | Не более одного на live ticket; slot всё ещё active |
| Completion | Только matching ticket; success означает уже выполненный владельцем I/O и полный cleanup TCP/TLS/RPC |
| DRAINED | active=0; необходимое условие transport shutdown, не разрешение esp_restart |
| Error/deadline5s | Sticky BLOCKED, никакого reopen, late success не снимает fault |

Старый completion не затрагивает новый slot даже в том же epoch, поскольку
serial уникален. Duplicate revoke не продлевает срок. Callback не получает
блокирующего mutex: модель owner command queue; pthread mutex существует только
в host scheduling wrapper. Линеаризация происходит при обработке команды, не при
её enqueue и не при физическом обрыве сети.

Реальный adapter обязан обеспечить bounded command delivery, lost/overflow→fault,
отзыв admission, способ отмены каждой библиотеки, retirement sessions и результат
cleanup. Нельзя закрывать чужой fd из callback и предполагать отсутствие FD reuse.
Если owner блокируется внутри SDK I/O, tick не исполняется; deadline модели НЕ
прерывает вызов. Эти adapters/гарантии остаются BLOCKED.

## Инварианты и границы доказательства

| ID | Проверенное свойство | Остаточное обязательство |
|---|---|---|
|P2-01|Permit<=1/boot, не раньше30min+jitter|Один объект/owner на настоящий boot; monotonic clock |
|P2-02|Failures6 не блокирует новые slow slots|Для реального recovery нужны reset/config/network proof |
|P2-03|STORE и success/readback предшествуют permit|Реальный durable backend; bool success не доказательство |
|P2-04|Любая storage error/late ACK запрещает permit|Ambiguous write может быть committed |
|P2-05|Replay valid ledger не уменьшает boot cooldown|Anti-rollback identity НЕ обеспечена |
|P2-06|Revoke запрещает новые admissions, старые учтены|Serialized owner delivery, queue loss/latency |
|P2-07|Ticket reuse/duplicate completion не освобождает новую операцию|Adapter не копирует ownership/не лжёт о cleanup |
|P2-08|Cleanup failure/deadline sticky BLOCKED|Не равнозначно закрытию реально зависшего socket |
|P2-09|Ни gate drained, ни ledger permit не вызывают reboot|Композиционный coordinator/executor ещё не реализован |
|P2-10|Production/диагностика и их guards неизменны|Никаких новых runtime guarantees им не приписывается |

## Credentials и restart

RAM-only не переживает reboot. Plain NVS для реальных secrets не принимается
без отдельного security решения. Encrypted NVS требует согласованного provisioning;
HMAC auto-generation способен писать eFuse. RTC_NOINIT не secure vault и не
устойчив к power loss. Новый backend credentials НЕ реализован и не активирован.
Ledger не содержит secrets; updates credentials и бюджета должны быть разделены.

В ESP-IDF5.5.6 nvs_commit сейчас no-op, set_blob может уже записать новое значение;
REMOVE_FAILED неоднозначен. nvs_set_str имеет debug log value. Нельзя превращать
set error в «точно ничего не сохранено» или включать unrestricted SDK debug logs.

esp_restart синхронно вызывает shutdown handlers, включая Wi-Fi stop, перед
restart_noos и его RTC WDT. Общий WCET не доказан. Watchdog timeout — аварийный
путь, не доказательство cleanup/persist/graceful shutdown. Не обходить handlers.

## HIL readiness, NOT RUN

Новая аппаратная работа не разрешена. Использовать только отдельную S3 и AP после
нового разрешения и закрытия backend/validation/executor контрактов. Сохранён
[предыдущий preflight/rollback план](FR01_RECOVERY_HIL_PLAN.md); P2 уточняет:

1. Провести SDK NVS recovery suite и host adapter contract tests до физической записи.
2. На отдельной storage partition с синтетическими данными: power cuts при set,
   commit/readback, page move/erase; no-free-pages и обе damaged copies без auto-erase.
3. Измерить actual writes/erase и heap/stack, протестировать30min hold через software
   reset/power loss/brownout; uptime другого boot не должен давать credit.
4. Отсутствие AP сутками, возврат после шестой неудачи: новый limited attempt,
   затем реальное новое соединение только с доказанным source/reset/validation.
5. Held TCP/TLS/RPC calls, dropped completions/cleanup errors: admission revoked,
   no invalid close/free, BLOCKED при недоказанном retirement.
6. Измерить каждый shutdown handler, но отсутствие hang за N прогонов не WCET proof.
7. Никакого Dahua/Telegram/реальных credentials; echo/history off, logs вне Git,
   backup+restore и layout/security state согласовать заново для отдельной платы.

Подробные фактические проверки: [P2 verification](FR01_P2_VERIFICATION.md).
