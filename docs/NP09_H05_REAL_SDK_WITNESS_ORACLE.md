# NP-09/H05 — Real SDK Witness Oracle

Дата: 2026-11-08. Ветка: `lab/np09-h05-held-sdk-20261107`.
Предварительный oracle для HIL-теста с реальным ESP-IDF SDK.

## Проблема

Предыдущий H05 HOST PASS использует pthread fake `esp_event_post_to`
с контролируемым barrier. Это доказывает корректность NP08 lease
protocol, но **не** подтверждает поведение при реальном SDK вызове
на ESP32-S3. Для аппаратного H05 PASS необходим независимый witness
того, что producer находится внутри настоящей реализации
`esp_event_post_to` в момент STOP.

## Анализ ESP-IDF v5.5.6 `esp_event_post_to`

Файл: `components/esp_event/esp_event.c`, строки 954–1042.

### Последовательность выполнения для taskless custom loop

```
esp_event_post_to(loop, base, id, data, size, ticks_to_wait):
  1. assert(event_loop)
  2. Validate base/id
  3. portENTER_CRITICAL(&loop->state.lock)
  4. Check atomic_load(&loop->state.deleting)
  5. loop->state.posts_in_flight++          ← WITNESS POINT A
  6. portEXIT_CRITICAL(&loop->state.lock)
  7. Allocate event_data copy (calloc)
  8. if loop->task == NULL:
     a. xSemaphoreTakeRecursive(loop->mutex, ticks_to_wait)  ← BLOCKING POINT 1
     b. Check running_task
     c. xSemaphoreGiveRecursive(loop->mutex)
     d. xQueueSendToBack(loop->queue, &post, ticks_to_wait)  ← BLOCKING POINT 2
  9. portENTER_CRITICAL(&loop->state.lock)
  10. loop->state.posts_in_flight--
  11. portEXIT_CRITICAL(&loop->state.lock)
  12. return err
```

### Ключевые наблюдения

1. `posts_in_flight` — счётчик SDK, инкрементируемый в critical
   section до любой блокирующей операции (шаг 5). Это самый ранний
   SDK-internal witness, что вызов начат.

2. `xSemaphoreTakeRecursive(loop->mutex, ticks_to_wait)` (шаг 8a)
   — первая потенциально блокирующая точка. При `ticks_to_wait > 0`
   producer может ждать здесь, если mutex удерживается owner dispatch.

3. `xQueueSendToBack(loop->queue, &post, ticks_to_wait)` (шаг 8d)
   — вторая блокирующая точка при полной очереди.

4. Между шагами 5 и 10 producer **гарантированно внутри SDK**.

## Выбранный метод: локальный component override `esp_event`

### Обоснование

ESP-IDF CMake позволяет проекту переопределить системный компонент,
разместив одноимённый каталог в `components/`. Это стандартный
механизм ESP-IDF, не patch глобальной установки.

Создаётся **изолированная копия** `esp_event` только в
`experiments/np09/idf/components/esp_event/`, с единственным
изменением: условный test-only hook внутри `esp_event_post_to`,
защищённый `CONFIG_NP09_H05_SDK_WITNESS`.

### Точка инструментации

После `posts_in_flight++` (шаг 5) и `portEXIT_CRITICAL` (шаг 6),
перед аллокацией данных (шаг 7):

```c
#if CONFIG_NP09_H05_SDK_WITNESS
    extern void np09_h05_sdk_entered_hook(void);
    np09_h05_sdk_entered_hook();
#endif
```

Hook вызывается:
- После инкремента `posts_in_flight` — SDK знает о вызове
- До mutex/queue — producer ещё не начал настоящую работу
- В контексте вызывающей задачи — не ISR

### Реализация hook

`np09_h05_sdk_entered_hook()` в отдельном `h05_probe.c`:
1. Атомарно устанавливает флаг `h05_sdk_entered = true`
2. Ожидает на FreeRTOS binary semaphore `h05_sdk_gate`
   с ограниченным timeout (2000 ms)
3. Если timeout — устанавливает `h05_sdk_timeout = true` и
   возвращается (SDK продолжает нормально)

Owner (app_main):
1. Ждёт `h05_sdk_entered == true` (bounded poll)
2. Выполняет STOP
3. Проверяет `np08_sdk_teardown() == NP08_WAIT`
4. Проверяет SDK unregister/delete counters = 0
5. Освобождает `h05_sdk_gate`
6. Ждёт завершения producer task
7. Проверяет lease_count = 0 и корректный retire/quarantine

## Предопределённые критерии HIL

| ID | Условие | Ожидание |
| --- | --- | --- |
| W01 | Hook компилируется только при `CONFIG_NP09_H05_SDK_WITNESS=y` | Без флага hook отсутствует в ELF |
| W02 | Producer вызывает реальный `esp_event_post_to` | Hook срабатывает внутри SDK |
| W03 | `h05_sdk_entered` установлен | Owner видит witness до STOP |
| W04 | `np08_lease_count == 1` при entered | Lease удерживается |
| W05 | Owner STOP при entered+lease=1 | STOP OK |
| W06 | `np08_sdk_teardown()` при held lease | Строго `NP08_WAIT` |
| W07 | SDK unregister/delete counters при held | Строго 0/0 |
| W08 | Повторный teardown при held lease | `NP08_WAIT`, 0/0 |
| W09 | Освобождение gate → SDK завершается | Producer завершает `esp_event_post_to` |
| W10 | Lease освобождена после SDK return | `lease_count == 0` |
| W11 | Teardown после release: успех SDK | `NP08_RETIRED`, unregister/delete=1/1 |
| W12 | Teardown после release: ошибка SDK | `NP08_QUARANTINED`, unregister/delete=0/0 |
| W13 | Post после STOP | `NP08_BLOCKED` |
| W14 | Timeout hook (gate не открыт 2000ms) | `h05_sdk_timeout`, fail-closed |
| W15 | Factory restore после теста | Rollback PASS, UART diagnostic |

## Влияние на timing и семантику SDK

Hook добавляет задержку между `posts_in_flight++` и mutex take.
Это **изменяет** timing реального SDK: producer ждёт на
semaphore вместо немедленного продолжения. Однако:

1. SDK `posts_in_flight` уже инкрементирован — SDK считает вызов
   активным
2. NP08 lease уже захвачена — owner видит lease=1
3. Задержка до mutex/queue не нарушает SDK invariants:
   - `deleting` check уже пройден
   - Другие producers не блокируются (hook — per-call)
   - Dispatch продолжает работать (mutex свободен)

**Ограничение:** этот тест доказывает корректное поведение NP08
при SDK post в ходе выполнения, но timing отличается от
production. Результат: "при удерживаемом SDK вызове teardown
защищён" — **не** "timing production идентичен".

## Состояния теста

```
INIT → PRODUCER_CREATED → SDK_ENTERED (witness) →
  OWNER_STOP → TEARDOWN_WAIT → GATE_RELEASED →
    → SDK_RETURN_OK → LEASE_RELEASED → RETIRED
    → SDK_RETURN_FAIL → LEASE_RELEASED → QUARANTINED
```

При timeout:
```
SDK_ENTERED → GATE_TIMEOUT → SDK_CONTINUES →
  → FAIL_CLOSED (не считать PASS)
```

## Файловая структура

```
experiments/np09/
  h05_probe.c              — HIL test logic
  h05_probe.h              — public interface
  idf/
    components/
      esp_event/            — isolated component override
        CMakeLists.txt
        esp_event.c         — копия SDK + conditional hook
        Kconfig             — копия SDK Kconfig
        include/            — копия SDK headers (неизменённые)
    main/
      Kconfig.projbuild     — + CONFIG_NP09_H05_AUTORUN, CONFIG_NP09_H05_SDK_WITNESS
      main.c                — + H05 autorun branch
      CMakeLists.txt        — + h05_probe.c
```

## Контрольные проверки перед HIL

1. `nm` ELF с `H05_SDK_WITNESS=n`: символ `np09_h05_sdk_entered_hook` отсутствует
2. `nm` ELF с `H05_SDK_WITNESS=y`: символ присутствует внутри `esp_event_post_to`
3. `objdump -d` подтверждает call instruction внутри `esp_event_post_to`
4. Размер образа ≤ 1 MiB factory partition
5. Все существующие host тесты NP01–NP09/H02–H04 PASS

## Ограничения

- Hook **не** доказывает корректность SDK при всех scheduling
  вариантах. Он фиксирует одну конкретную точку.
- FreeRTOS semaphore wait внутри `esp_event_post_to` не
  предусмотрен оригинальным SDK — это искусственная пауза.
- Результат не переносим на другие версии ESP-IDF без повторной
  верификации `esp_event_post_to`.
- Component override отключает обновления `esp_event` при смене
  SDK версии до ручной сверки.
- Тест на одном экземпляре hardware не является статистическим
  доказательством.

Production остаётся **BLOCKED**.
