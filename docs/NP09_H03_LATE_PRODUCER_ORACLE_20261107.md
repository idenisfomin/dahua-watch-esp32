# NP-09/H03 — независимый oracle позднего producer после STOP

Дата: 2026-11-07. База: H01/H02 physical PASS, factory restore PASS
(`docs/NP09_HIL_DEVICE_VERIFICATION_20261107.md`), чистый HEAD
`1be6ffc`. Лабораторная ветка `lab/np09-h03-late-producer-20261107`.

## Требование, граница доказательства

Испытать **только** доказуемый узкий контракт: отдельная настоящая FreeRTOS
producer task, подготовленная до STOP, вызывает `np08_sdk_post` строго
после публикации STOP владельцем. Вторая попытка после RETIRED.
Обе попытки должны быть отвергнуты **до** вызова ESP-IDF
`esp_event_post_to`; одна ранее разрешённая synthetic
dispatch должна вызвать callback ровно один раз.
Это НЕ тест произвольного старого callback, не multi-producer race
со вставкой внутри SDK, не доказательство отсутствия задержанного
чужого callback, не FreeRTOS worker join и не real TCP/TLS.

SDK: ESP-IDF v5.5.6; `xTaskCreateStatic`, task notifications,
custom event loop `task_name=NULL`, `np08_sdk_post/stop/teardown`.
Статические TaskHandle/TCB/stack/owner структуры остаются
действительными до перезагрузки даже при ошибке. Не удалять задачу
принудительно, не освобождать контекст в ошибочном состоянии.
Никаких Wi-Fi/Dahua/Telegram/NVS/eFuse операций.

## Инварианты

1. Единственный владелец создает custom loop и исполняет callback через
   `esp_event_loop_run` только из своей задачи; producer не получает
   handle и не вызывает SDK напрямую.
2. Реальная отдельная producer task получает READY перед STOP, но
   заблокирована до явного разрешения owner; READY имеет bounded deadline.
3. Сначала выполняются dispatch ровно одного synthetic event,
   PARKED, затем STOP. Только после успешного STOP владелец
   разрешает первую producer попытку.
4. Владелец дожидается ACK результата producer с ограниченным сроком;
   при timeout, ошибке уведомления, неверном статусе — FAIL/QUARANTINE
   и **без SDK unregister/delete**, чтобы не освобождать
   потенциально используемое событием состояние.
5. Первый post после STOP должен возвратить `NP08_BLOCKED`;
   счетчик вызовов callback остался 1, lease_count 0.
6. Только после подтверждения первого отказа вызывается teardown;
   результат строго `NP08_RETIRED`; затем вторая producer попытка
   после RETIRED должна снова дать `NP08_BLOCKED`.
7. Синтетический producer в случае успеха остается навсегда
   пассивным/блокированным на boot-lifetime статическом стеке.
   Это **НЕ** подтверждённый join или фактическое освобождение задачи.
8. Не повторять сеть, не активировать real owner admission, не удалять
   клиентов Dahua, не публиковать пароль/токен.
9. Не использовать `esp_event_loop_run` после STOP или RETIRE:
   отсутствие нового callback наблюдается в заданном сценарии,
   но не доказывает подавление асинхронных чужих вызовов.
10. Default `CONFIG_NP09_HIL_AUTORUN=n` и новый
    `CONFIG_NP09_H03_AUTORUN=n`. Нельзя разрешить оба режима.
    Для HIL — изолированный 16MB image; запись только 0x10000,
    в пределах фабричного factory раздела 0x100000, с проверкой
    SHA256, partition table, исходного backup и обязательным rollback.

## Независимый oracle для C host / HIL (R34+)

| ID | Сценарий | Ожидается |
| --- | --- | --- |
| H03-R34 | Создать owner, открыть loop, один post+dispatch | callback_hits=1, owner task идентичен |
| H03-R35 | Создать producer task и дождаться READY до STOP | готов, но post не отправлен |
| H03-R36 | STOP и только затем разрешить producer | отдельная task вызывает post -> NP08_BLOCKED |
| H03-R37 | После первой ACK продолжить teardown | строго NP08_RETIRED, без активных leases |
| H03-R38 | После RETIRE разрешить 2-ю попытку | NP08_BLOCKED, callback_hits=1 |
| H03-R39 | Неверная фаза/попытка post без STOP | FAIL, owner не должен обойти требование |
| H03-R40 | Ошибка task creation/READY timeout | FAIL, запрет teardown при неопределённом producer |
| H03-R41 | Не пришёл late-stop или late-retired ACK | FAIL, контекст сохранён |
| H03-R42 | Producer неожиданно возвращает OK/WAIT/STALE | FAIL, остановить teardown |
| H03-R43 | Порча/replay/отсутствие любой записи журнала | независимый parser REJECT |
| H03-R44 | Поддельный END=pass / hits>1 / неправильный порядок | parser REJECT |
| H03-R45 | Один весь успешный transcript | SCHEMA_OK (NOT_HIL_VERIFIED) |
| H03-R46 | В host mock SDK post_count после H03 >1 | FAIL (отсутствие нового SDK post) |
| H03-R47 | HIL image checksum/Flash geometry/backup mismatched | HARD STOP до записи |
| H03-R48 | HIL post-write, UART, restore + verify | при завершении попытки восстановить factory app |
| H03-R49 | Попытка трактовать H03 как real TLS/worker join | BLOCKED, никакого production допуска |

## Формат отчётности

Строго 10 строк с префиксом `NP09H03|` в порядке:
`BEGIN(v=1,mode=late_producer,sdk=5.5.6)`;
`EVENT(open,ok)`; `EVENT(dispatch,ok,hits=1)`;
`EVENT(worker_ready,ok)`; `EVENT(park,ok)`;
`EVENT(stop,ok)`; `EVENT(late_stop,blocked,hits=1)`;
`EVENT(retire,retired)`;
`EVENT(late_retire,blocked,hits=1)`;
`END(result=pass,hits=1)`.
При любой ошибке вывести `END result=fail` (невалидный
для успешного parser) и сохранять статические ресурсы.
Хостовый parser всегда возвращает только
`TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)`, никогда
независимую аттестацию устройства.

## Критерии приёмки

До изменения C-кода зафиксировать этот oracle в отдельном Git-коммите.
Затем C host test (ASan/UBSan/Clang), негативные сценарии,
source mutation controls, SDK ESP32-S3 default build и отдельный
H03 AUTORUN compile-only build, NP01–NP09 host-regressions,
TGCM и при наличии offline S3 Autopilot.
HIL только на подтверждённой лабораторной S3 с сохранением
проверенного текущего factory app и отдельным readback после
rollback. H03 PASS — **ограниченный** факт двух отказов
после STOP/RETIRE, не гарантия многопоточной quiescence.
