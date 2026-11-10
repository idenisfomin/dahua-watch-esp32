# NP-09/H04 — независимый oracle SDK dispatch semantics (2026-11-07)

## Исходные данные и реальный отказ

База: H04 исходный oracle `76d305e`, диагностика
`3c399a8`/`09dbc21`, bounded SDK post oracle `2cef9a1`,
bounded implementation `333920f`. Все три H04 HIL-прогона
на реальной лабораторной S3 получили FAIL, с успешным
восстановлением factory app и non-app readback:
1) первая попытка: `wave_ack status=fail`;
2) диагностическая: NP08 results `5,2,2,5`, phase `FAILED`;
3) bounded post: `dispatch status=fail`.

Никакого H04 PASS на железе ещё не было.

## Подтверждённая семантика SDK v5.5.6

В установленном ESP-IDF commit
`880a203ae603d08a94d06aa01e0d6761958e5e9e`
`components/esp_event/esp_event.c`:
`esp_event_loop_run(handle, ticks_to_run=0)` использует
`remaining_ticks=0`, после обработки одного события
выполняет `if (remaining_ticks <= 0) break`.
Поэтому при уже поставленных в queue четырёх событиях
**один успешный вызов может обработать только первое**.
`ESP_OK` не доказывает, что очередь пуста. Этот факт
был пропущен предыдущим H04 host SDK mock, который
ошибочно обрабатывал все четыре события за один run.

## Независимые условия D-01..D-09 ДО изменения кода

- D-01: не изменять `np08_sdk_dispatch` и семантику
  штатного `esp_event_loop_run`; H02/H03 должны
  сохранять прежние контракты.
- D-02: для каждой волны из четырёх подтверждённых
  producer posts владелец выполняет **ровно четыре**
  последовательных bounded `np08_sdk_dispatch` вызова
  в рамках текущего SDK v5.5.6, без других producer
  notifications внутри dispatch.
- D-03: после **каждого** SDK dispatch должен увеличиться
  `h04_callbacks` ровно на 1. Нулевой прирост,
  прирост более 1, SDK error, неверный owner task
  или unexpected callback => FAIL, без SDK teardown.
- D-04: после четырёх dispatch общий callback count равен
  `4*wave`; всего восьми волн — 32 callbacks.
  Сохраняются исходные ожидания: 32 accepted,
  0 pre-STOP rejected, 4 after STOP blocked,
  leases=0, `NP08_RETIRED` только после ACK.
- D-05: host-mock `esp_event_loop_run(...,0)`
  должен моделировать не более **одного**
  dequeue+callback за вызов и считать число SDK
  dispatch invocations. 8 × 4 = **32**.
- D-06: запустить улучшенный host-mock сначала
  против старой H04 реализации; ожидаемый негативный
  результат — FAIL, что доказывает недостаточность
  прежнего mock. Затем исправить C и получить PASS.
- D-07: fault `drop_callback`, SDK dispatch failure,
  truncated queue, stale ACK должны отвергаться
  с сохранением контекста и без auto retry.
- D-08: положительный serial H04 формат **не менять**:
  те же 15 строк с 8 WAVE и END accepted=32/rejected=4/hits=32.
  Строгий валидатор не должен признавать формат
  аппаратным доказательством.
- D-09: выполнить NP08, H02, H03, H04, NP01–NP08,
  TGCM и ESP-IDF build/size после исправления;
  физическую ESP32 в рамках этой диагностической
  доработки повторно **не прошивать**.
  H04 HIL остаётся FAIL/NOT VERIFIED.

Это документированное исправление ошибочного предположения
о семантике SDK, а не ослабление проверок. Производственный
admission и реальный TCP/TLS по-прежнему BLOCKED.
