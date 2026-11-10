# NP-09/H05-RACE — независимый oracle порядка phase/lease при SDK error

Дата 2026-11-07. Добавление к `NP09_H05_HELD_SDK_ORACLE_20261107.md`
до исправления кода. Основание: review установленной реализации
`experiments/np08/loop_owner.c`.

## Верифицируемая гипотеза

`np08_owner_can_unregister` сначала читает `phase`,
затем отдельно читает `leases`, и после `leases==0`
не перечитывает `phase`. В другом ядре `np08_end_post`
при SDK error публикует `phase=NP08_FAILED` **до**
финального decrement leases.

Контрольное чередование:

1. Owner STOP и worker PARKED; producer внутри fake SDK имеет lease=1.
2. Owner входит в `np08_owner_can_unregister` и дважды
   видит `NP08_STOPPED`.
3. Прямо **перед** проверкой `np08_lease_count`
   test-only hook внутри instrumented temp копии исходника
   разрешает fake SDK error, дожидается pthread join.
   Post thread публикует `NP08_FAILED`, освобождает lease до 0.
4. Owner продолжает `np08_owner_can_unregister`.
   **Ожидаемый результат:** `NP08_QUARANTINED`;
   SDK unregister/delete **не вызываются ни разу**.
   Никакого `NP08_RETIRED`.
5. Прежнее поведение без повторной phase-check после lease
   теоретически может пропустить failure и вызвать SDK
   unregister до повторной проверки `np08_owner_unregistered`.

Тест должен **сперва показать FAIL на текущем коде**,
затем PASS после минимального исправления.
Source injection только во временной копии `loop_owner.c`
(`/tmp`), без записи в Git: обернуть `np08_lease_count`
вызовом test-only barrier точно после двух проверок phase.
Не изменять semantic oracle для достижения PASS.

## Доказательство через память C11

SDK error thread выполняет `atomic_store(phase, FAILED,
memory_order_release)` до `atomic_compare_exchange(leases,
new_count=0, memory_order_seq_cst)`. Owner читает
`leases` через `memory_order_seq_cst`; acquire-наблюдение
последнего decrement синхронизирует предшествующую запись
`phase=FAILED`. **Повторное** `atomic_load(phase,
memory_order_acquire)` **после** наблюдения нулевого
leases должно видеть failure и запретить SDK unregister.
Первая загрузка phase до leases не гарантирует этого.

## Критерии после исправления

- RACE-01: единственный trap внутри fake SDK до release.
- RACE-02: STOP получает owner до error release.
- RACE-03: hook заставляет publisher сообщить FAILED,
  завершить producer и установить leases=0 строго между
  первой phase-check и окончательным выводом об unregister.
- RACE-04: без fix test FAIL именно потому, что SDK unregister
  фактически вызван или gate вернул OK.
- RACE-05: с fix gate возвращает QUARANTINED, SDK
  unregister/delete счётчики ноль.
- RACE-06: успех SDK при удержанном lease возвращает
  WAIT до подтверждённого завершения и допускает RETIRED после.
- RACE-07: NP08 R41/R44/R50, H02/H03/H04 и H05 host
  регрессии повторно PASS; SDK ESP-IDF compile/link PASS.
- RACE-08: в отчёте указать ограничение:
  одна искусственная перестановка и исходная модель не
  доказывают отсутствие всех многопоточных гонок.

Не выполнять физическую прошивку в рамках исправления
гипотезы, eFuse/NVS/erase, Dahua/Telegram запрещены.
Production BLOCKED.
