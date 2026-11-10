# T201-G1.1 — отдельный проход code/security review

2026-10-31. Самопроверка тем же Codex после реализации и запусков тестов;
не независимый внешний аудит. Scope: diff от
4655ef789a0a712422a0fa64241d461999ea1aae, общий controller/observer,
новые тесты/оракулы, журнал, compile graph/ELF, документация.

## Вывод

P0/P1 регрессий от данной коррекции не обнаружено в рассмотренном offline scope.
P2 дефект противоречивого link после STOP/DISCONNECT исправлен. Исходный S50
упал с exit134 и link=1 при started=0; тот же тест теперь PASS с link=0.
Это подтверждение конкретного диагностического инварианта, не reconnect proof.

## Проверенные границы

- phase_allows вызывается до изменения flags; O_IGNORED не является ACK и не
  подделывает источник. Sequence не сбрасывается, насыщение остаётся fault.
- STOP/DISCONNECT очищают link/ip/validated до SDK; SDK failure сохраняет fault.
  При ошибке STOP started=true допускается как неизвестность остановки, но
  события не активируют flags и execute не вызывает SDK. S61 это явно проверяет.
- initialized/boot_used не сбрасываются. После STOP нет повторного JOIN/start,
  CONNECT заблокирован; S64 проверяет неизменность calls и stop_calls.
- Дубликаты CONNECTED в permitted phase не становятся fault; S58 проверяет
  их до и после GOT, S59 — первое подключение. Не отвергаются все CONNECTED.
- DISCONNECTED/STOP/LOST остаются консервативными loss observations. Поздний
  DISCONNECTED новой попытки может ухудшить диагностику; source epoch неизвестен.
- Fault остаётся sticky даже при ACK. Изменение marker bookkeeping не снимает
  fault и не открывает gate. Deadline-first порядок сохранён.
- Callback/input не получают нового доступа к owner state. Фильтр owner-only;
  mutex/ожиданий/SDK действий в callback не добавлено. TSan отдельно от ASan.
- Нет новых queue objects, allocations, destructors, регистраций или teardown.
  Retention до reboot сохранён. Не заявляется отсутствие утечек внутри SDK.
- В журнал добавлены только event enum и phase_allowed. Исходный base/id/time
  остаётся виден, source/producer UNKNOWN и gate CLOSED неизменны. S50 проверяет
  саму строку журнала, а не только конечные flags.
- Парсер/операторские команды, synthetic credentials policy, RAM storage,
  nvs_enable=0 и SDK log suppression не менялись. Проверка fixture leakage
  в runner охватывает stdout и stderr.
- Тесты используют настоящий controller.c; SDK stubs не менялись. Oracle
  сформулирован до fix; ранее существующие 34 сценария/assertions не ослаблялись.
  Новые 15 проверяют flags, counts, sequence и запрет повторных SDK calls.
- Production source/C3 diff пуст; повторная production сборка, 976 compile units,
  build.ninja и ELF без diagnostic references/symbols. Размер production прежний.

## Оставшиеся риски и ограничения

| Приоритет | Свойство | Статус |
|---|---|---|
|P1, прежний hardware риск|Ошибка stop/start не доказывает radio-off; возможна активность SDK после fault|HIL BLOCKED; только отдельная плата и isolated AP после разрешения|
|P1, прежний SDK риск|Внутренние post errors, driver quiescence/rollback не видны полностью через public API|UNKNOWN; instrumentation отдельной копии SDK, не текущего installation|
|P2|Старое positive event после нового явного CONNECT может пройти phase filter|Известная граница; NETWORK_UNVERIFIED, transport CLOSED, source UNKNOWN|
|P2|Поздний loss/STOP может консервативно инвалидировать новую попытку|Нет доказанной корреляции; не реализовывать production reconnect из этого фильтра|
|P2|printf latency, heap/stack/WDT, UART и FreeRTOS SMP реально не измерены|HIL BLOCKED; host TSan не заменяет стенд|
|P2|libc/RTOS queue/SDK могут удерживать копии synthetic credentials в RAM|Прежнее ограничение; absolute erasure не заявляется|
|P3|phase_allowed означает допуск по фазе, не успешность snapshot или физическую связь|Явно определено в отчёте и README|

ACK-only контрпример T201-F остаётся воспроизводимым. Hardware security state,
ревизия/USB/актуальная Flash layout UNKNOWN. Никаких USB/сетевых/Flash/eFuse
действий, RPC2/Telegram, production изменений, push или merge не выполнено.

Перед будущим HIL — [существующий preflight/backup/restore план](T201G_HIL_EXECUTION_PLAN.md).
Дополнительно проверить логи после STOP/DISCONNECT: поздние positive events
наблюдаемы, phase_allowed=0, flags не оживают, gate=CLOSED. Отсутствие поздних
событий на одном стенде не доказывает невозможность их доставки.
