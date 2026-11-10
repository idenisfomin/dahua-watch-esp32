# NP-09/H04 — независимый oracle ограниченного SDK mutex wait

2026-11-07. База: H04 frozen oracle `76d305e`, H04 host
commit `0d667ad`; первый HIL `9a24a80c...` — FAIL,
второй диагностический HIL `4f26e270...` — FAIL;
оба factory restore/verify 1MiB PASS.

## Проверенные исходники ESP-IDF 5.5.6

Локальный SDK commit `880a203ae603d08a94d06aa01e0d6761958e5e9e`,
`components/esp_event/esp_event.c`, метод `esp_event_post_to`:
для `task_name=NULL` используется
`xSemaphoreTakeRecursive(loop->mutex, ticks_to_wait)`;
после получения mutex — `xQueueSendToBack` с тем же
`ticks_to_wait`. При неуспешном получении mutex/постановке
возвращается `ESP_ERR_TIMEOUT`.

Текущий `np08_sdk_post` передаёт **0 ticks**. В физическом
H04: ACK=1,1,1,1, core=0,1,0,1, NP08 results=5,2,2,5,
phase=NP08_FAILED, hits=0, leases=0. Это согласуется с
временной конкуренцией за SDK mutex; конкретный `esp_err_t`
для первой ошибки на плате **не логировался**, поэтому это
вероятная причина, не самостоятельно подтверждённое
измерение `ESP_ERR_TIMEOUT`.

## Замороженный до кода контракт B01–B11

- B01: сохранить старый `np08_sdk_post(s,t)` nonblocking
  с передачей `ticks_to_wait=0`; не менять старую семантику.
- B02: добавить `np08_sdk_post_bounded(s,t,wait_ticks)` для
  экспериментального H04, допускающего `0..10` FreeRTOS ticks.
  Выше 10 (включая portMAX_DELAY) возвращать `NP08_INVALID`
  **без SDK post и без нового lease**.
- B03: при `wait_ticks=10` реальный ESP-IDF может ожидать
  mutex и затем очередь; это **два возможных последовательных
  ожидания по 10 ticks**, а не единый deadline 10 ticks.
  Никогда не считать ожидание бесконечным или гарантированным.
- B04: каждая bounded операция сначала получает producer lease
  NP08, затем обращается к SDK и освобождает lease по тому же
  доказательному порядку, что старый интерфейс.
- B05: SDK `ESP_OK` + успешно завершённый lease ⇒ NP08_OK;
  отказ/timeout при любом wait ⇒ `NP08_QUARANTINED`,
  NP08_FAILED и no unregister/delete. Повторно не отправлять.
- B06: STOP перед bounded post ⇒ `NP08_BLOCKED`,
  SDK не вызывается, никакой stale handle read.
- B07: STOP при удерживаемом SDK lease ⇒ teardown
  `NP08_WAIT` до освобождения lease; проверить существующие
  многопоточные R41/R44 + новый bounded сценарий.
- B08: host fake с имитированной mutex contention на
  `ticks=0` должен отвергнуть nonblocking вызов;
  bounded 10 должен пройти при отсутствии других отказов.
- B09: H04 host fake должен проверять фактические
  `ticks_to_wait=10` при каждой из 32 разрешённых отправок;
  STOP даёт четыре запрета без вызова SDK.
- B10: SDK fault при bounded wait по-прежнему
  fail-closed; неправильные core/ACK/callback count не
  становятся допустимыми.
- B11: повторный HIL только после PASS host/regression,
  exact binary SHA, fresh private backup, device identity/
  partition proof и mandatory factory app restore+verify.
  Даже HIL PASS — bounded SMP сценарий, не отсутствие
  всех возможных data races / production TLS release.

Не переопределять H05 (STOP внутри удерживаемого lease),
H06 (callback race), H07 (намеренный overflow), H09
(длительная нагрузка). eFuse/Flash Encryption/NVS/OTA,
Dahua/Telegram, auto-delete остаются вне области.
Нельзя ослаблять старые oracle или подменять исходную
ошибку непроверяемым предположением.
