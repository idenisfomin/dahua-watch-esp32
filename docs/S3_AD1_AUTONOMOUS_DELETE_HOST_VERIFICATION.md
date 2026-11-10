# S3-AD1 — автономное удаление: результаты host-only policy model

Дата: 2026-11-04. Ветка `lab/s3-autodelete-policy-model-20261104`.
Base: clean `306cf18`. Doc-first спецификация `574abd7`.

## Подтверждено в исходниках

`firmware/esp32s3/main/s3_autodelete_model.[ch]` содержит **только**
синтетическую модель решения о возможном удалении; сетевых, Flash,
Telegram, RPC, Dahua API, callbacks, deleteUser или системных вызовов нет.
`s3_ad_model_production_admitted()` всегда возвращает `false`.
`app_main` и исходный read-only RPC2-клиент не изменены.
Модуль скомпилирован для ESP32-S3, но не вызывается из приложения.

Модель принимает заранее утверждённый разрешённый список (с `admin`),
не доверяет первому попавшемуся снимку, требует два последовательных
эквивалентных полных снимка и разрешает в симуляции не более одного
пользователя за раз, не относящегося к административной группе или
известным защищённым именам. Перед модельным «намерением» проверяет,
что все заранее разрешённые пользователи присутствуют с неизменными
группами. Один intent на один candidate, затем контроль исчезновения
в новом валидном снимке без автоматических повторов. Любая неоднозначность
⇒ `SUSPENDED`. «Исчезновение» не доказывает причинность удаления.

**Ключевое ограничение:** текущий Dahua parser фактически никогда не
возвращает `validated_complete=1`, всегда `0`. Тестовые снимки с
`1` являются предположением о доверенном источнике, не его доказательством.
Реальное auto-delete не включено и не может быть допущено этой моделью.

## Команды, фактически выполненные на Mac

| Проверка | Фактический результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_autodelete_model.sh` | PASS: 10 групп, сценарии AD01–AD16 и дополнительные негативные |
| Clang `-fsanitize=address,undefined` | PASS в составе host runner |
| Clang Static Analyzer | PASS в составе host runner |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | PASS: 19/19 |
| `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | PASS: 27/27 (26 host runner, 1 ESP-IDF v5.5.6 build) |
| `git diff --check` | PASS до фиксации отчёта |
| Compile-only artifact | `firmware/esp32s3/build/esp-idf/main/CMakeFiles/__idf_main.dir/s3_autodelete_model.c.obj` найден |
| Native host size | `sizeof(s3_ad_model_t)=10344`, `sizeof(users_snapshot_t)=5136` bytes; НЕ замер ESP32 heap |
| Diagnostic S3 binary size | 204720 bytes, `app_main` без изменений |
| HTTPS/HTTP RPC2 login/delete, Wi-Fi, Telegram, Flash, UART, eFuse, HIL | **NOT RUN** |

Сохранённый в игнорируемом `build/` JSON:
`build/s3-autopilot/report-20261104T133504Z-39412.json`,
`overall=PASS`, `27 PASS`, `hardware_hil=NOT_RUN`.

### Отдельный code/security review

- **P0 — реальные ответы Dahua:** `validated_complete=0`; не
  существует проверенного completeness oracle, protection flags,
  snapshot freshness и фактической consistency политики для модели XVR.
  Искусственный `owner_approved=true` не заменяет authenticated owner
  provisioning и не доказывает происхождение снимка.
- **P0 — сеть:** владелец сообщил, что исключает HTTPS, VLAN/изоляцию и
  запрет внешнего доступа к Dahua. Для RPC2 по HTTP активный атакующий в
  LAN может подменить ответ или запрос. Локальная модель не решает MITM;
  нельзя объявлять реальный auto-delete безопасным при этих условиях.
- **P0 — write API:** публичная спецификация Dahua описывает CGI
  `userManager.cgi?action=deleteUser`; неофициальный реестр — RPC2
  `userManager.deleteUser`. Они **разные протоколы**, конкретный
  DHI-XVR5104C-S2 firmware 3.218.0000002.5, params/reserved/role,
  авторизация, atomicity, ответ и rollback не проверены. Ни один
  endpoint удаления не вызван и не встроен в проект.
- **P0 — защита системных аккаунтов:** известные имена и group
  `admin` — лишь оборонительная эвристика. Возможные скрытые/reserved
  аккаунты конкретной прошивки пока неизвестны; нужен проверяемый
  источник системных флагов, не объявлять эвристику полной защитой.
- **P0 — durable recovery:** счётчик simulated intents, nonce/epoch и
  состояние ожидания содержатся только в RAM. Reboot сбрасывает модель
  в DISARMED, но пока нет аутентифицированного persisted intent/outcome;
  quota across reboot и безопасная самовосстановимость ещё отсутствуют.
- **P1 — память:** на native host модель занимает 10344 байт.
  Размещение на реальной S3, PSRAM/DMA ограничения и stack/heap ещё
  не проверены. Не помещать эту структуру на стек FreeRTOS task.
- **P1 — покрытие:** прошли синтетические unit tests и статический
  анализ, но не независимый red-team, не fuzz всех входов, не HIL,
  не лабораторный тест удаления и восстановления.

### Тестовый сбой, найденный при review

Дополнили правило проверки: новый полный снимок не может молча
терять или изменять учётную запись, которая есть в утверждённом
списке. Добавлены негативные тесты на исчезновение service-account
и изменение её группы. После усиления отдельный host runner
и полный offline autopilot повторно **PASS**.

## Статус

**S3-AD1 host-only model PASS. Real autonomous deletion NOT IMPLEMENTED /
NOT AUTHORIZED / BLOCKED by P0 gates.** Автономное удаление
остаётся центральным функциональным требованием FR-11 P0 после
однократной защищённой настройки; Telegram не должен запрашивать
каждое действие, только уведомлять.

Следующий проверяемый подэтап: read-only подтверждение реального API,
структуры учётных записей и полноты списка на тестовой Dahua;
затем исследование безопасного delete endpoint на изолированном
нерабочем test account **только по отдельному одобрению**.
Нужно проектировать durable intent/outcome ledger и ограничитель
действий при power-loss до подключения реального удаления.

Источники для контрактного исследования (не доказательство работы
на нашей firmware):
- Dahua HTTP API: https://wvthoog.nl/downloads/DAHUA_HTTP_API_3.26.pdf
- Неофициальный RPC2: https://github.com/H3xano/dahua-rpc-api/blob/main/modules/10-security-users.md
