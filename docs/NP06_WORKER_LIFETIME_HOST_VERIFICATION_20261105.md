# NP-06 — контракт безопасной точки worker и callback quiescence (2026-11-05)

## Исходные данные, Git и версия SDK

- Реально проверенный исходный Git: чистая ветка
  `lab/np05-freertos-mpsc-owner-20261105`, HEAD `e723882`.
  Этот HEAD отличается от старой записи `3cb0eee`; основанием
  разработки был именно `e723882`.
- Новая независимая ветка: `lab/np06-worker-quiescence-20261105`.
- ТЗ и независимый oracle `experiments/np06/SPEC.md` и
  `tests/ORACLE.md` закоммичены **до реализации**: `e03b245`.
- Host модель, статический SDK worker и негативные тесты: `754f1c3`.
- Проверена локальная установка ESP-IDF **v5.5.6**
  (`~/esp/esp-idf-v5.5.6`, Git `880a203a`),
  файл `components/freertos/FreeRTOS-Kernel/include/freertos/task.h`.
- Изучены `README.md`, `AGENTS.md`, `SECURITY_PRODUCTION_PLAN.md`,
  `PRD.md`, `ARCHITECTURE.md`, `TASKS.md`, `DECISIONS.md`,
  `STATUS.md`, NP-03/NP-04/NP-05 API и код.

## Подтверждённый SDK факт и решение по архитектуре

ESP-IDF v5.5.6 имеет `xTaskCreateStatic` (реализуется через
`xTaskCreateStaticPinnedToCore`), уведомления задач и
`vTaskDelete`. Комментарии в официальном `task.h` предупреждают:
часть освобождения памяти удалённой задачи может быть отложена
до idle task. В SDK **нет подтверждённого эквивалента
`pthread_join`** для обычной FreeRTOS задачи.

Поэтому NP-06 **не** отождествляет отметку PARKED с
`NP03_WORKER_EXITED` (в NP-03 стадия `WORKER_EXITED`).
Атомарный callback gate запрещает новые обращения к operation-owned
данным после STOP, но не гарантирует deregistration любых сторонних
ESP-IDF/event-loop callbacks.

Официальная документация:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/system/freertos_idf.html

## Реализованные файлы и контракт

`experiments/np06/worker_contract.[ch]` — host-only C11-модель
одной операции на boot-lifetime session. Точный ticket
`{epoch,serial,owner_id}`, состояния EMPTY→BOUND→ACTIVE→PARKED→
RELEASE_CANDIDATE и неизменяемый после ошибки QUARANTINED.
Повторное bind/reinit запрещено.

Callback admission реализован в одном `atomic_uint`:
высший STOP bit и 31-битный счётчик активных callbacks.
CAS осуществляет линейризуемую проверку STOP перед получением
ссылки. Проверка release требует STOP, PARKED, count=0 и
**двух отдельно предоставленных witness функций**.
Хостовые witness callbacks могут вернуть VERIFIED, PENDING либо FAILED;
PENDING блокирует публикацию, FAILED переводит в карантин.
Никаких результатов в NP-03/NP-05 автоматически не передаётся.

Время: `np06_owner_deadline` принимает monotonic `now_tick`
от владельца и вычисляет `uint32_t(now-start)`, при timeout
(1..INT32_MAX) вызывает QUARANTINED. Не предусмотрено ни
создание собственного таймера, ни принудительное удаление зависшей
task, ни восстановление после пропуска более одного оборота tick.

`experiments/np06/sdk_worker.[ch]` — **реальный исходный код
FreeRTOS** статического persistent worker с `xTaskCreateStatic`,
`ulTaskNotifyTake`, `xTaskNotifyGive`, `xTaskGetTickCount`.
Он вызывает только синтетический work callback и сообщает PARKED,
не удаляет FreeRTOS task и не вызывает HTTP/Dahua/Telegram.
Его platform witness функции **всегда возвращают PENDING**,
то есть не могут самовольно допустить выпуск ресурсов.

`experiments/np06/idf/` — независимый compile/link target с
пустым `app_main`; worker НЕ запускается. Не прошивать.

## Реально выполненные проверки

| Проверка | Команда/условие | Результат |
| --- | --- | --- |
| NP-06 frozen oracle | `sh experiments/np06/tests/run.sh` | **W01–W33 PASS**, exit 0 |
| Post-oracle review | тот же runner, R38–R42 | **5/5 PASS** |
| Sanitizers/static | `-fsanitize=address,undefined`, Clang Static Analyzer и `nm -u` | **W35 PASS**; диагностированных ошибок в тестируемых путях нет |
| Callback races | W29 с отдельным `pthread`, W30 с 30 000 enter/leave | **PASS** на Mac, не HIL |
| Повтор host runner | три последовательных host-прогона | **3/3 PASS** |
| Мутабельные negative controls | Временные изменённые копии исходника с отключёнными STOP, deadline или callback-count gate | **3/3 обнаружены** исходными проверками W14/W23/W16 |
| SDK target | `cd experiments/np06/idf && idf.py -DIDF_TARGET=esp32s3 build size` | **W34 PASS**, exit 0; отдельные Xtensa объекты `worker_contract.c.obj`, `sdk_worker.c.obj` подтверждены |
| NP-01..NP-05 regression | `sh experiments/npXX/tests/run.sh` для XX=01..05 | **PASS**, все exit 0 |
| TGCM regression | `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212 tests OK**, exit 0 |
| S3 Autopilot | `python3 tools/s3_autopilot.py --skip-build` | **30/30 PASS**, exit 0; report `build/s3-autopilot/report-20261105T205141Z-70729.json` |
| Основной S3 diagnostic | `cd firmware/esp32s3 && idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | **PASS**, exit 0; unchanged 204601 bytes size tool, DIRAM 59843; NP-06 not integrated |

Изолированный `idf.py size` сообщает 191433 байта учтённых
секций, DIRAM 56371. При инертном `app_main` linker удаляет
неиспользованные функции, поэтому цифры НЕ описывают реальное
потребление RAM/стека NP-06 на устройстве.
Изолированный target имеет тестовую конфигурацию Flash на 2MB,
не соответствует рабочей S3-N16R8 — **НЕ ПРОШИВАТЬ**.

## Security review: что остается незакрытым

1. **Нет FreeRTOS join и платформенного доказательства safe point**:
   worker периодически ждёт уведомления и существует до reboot;
   PARKED — сообщение синтетической задачи, не подтверждение
   удаления TCB или полного освобождения HTTP/TLS handle.
2. **Нет действительного unregister callbacks**: для реального
   event-loop/HTTP необходимо отдельно исследовать регистрацию
   handlers, остановку producer, lifetime callback context, возможные
   поздние вызовы и платформенные барьеры завершения. Gate работает
   только если каждый callback сначала делает `np06_callback_enter`
   и вызывает `leave` после последнего обращения к ресурсу.
3. **Позитивные host witness — моки**. SDK witness всегда PENDING.
   Статус RELEASE_CANDIDATE — лишь внутренний результат модели,
   он не вызывает NP-03 `worker_joined(true)` и не разрешает
   новые реальные TCP/TLS-сессии.
4. **Blocking perform неотменяем** данным контрактом. STOP
   закрывает gate, но не может остановить существующий сокет,
   предотвратить уже поставленные в очередь пакеты или досрочно
   вывести задачу из блокировки. Тайм-аут не освобождает её память.
5. **Deadline требует внешнего owner polling**. 32-битный tick
   может переполниться; нет собственного esp_timer или watchdog.
   При задержке проверки на полный оборот счётчика дедлайн
   может быть неверно истолкован.
6. **Межзадачные гонки/atomicity on real Xtensa не подтверждены HIL**.
   Компиляция и host pthread проверяют только ограниченные пути.
7. **Операции еще обходят NP-06**: NP-03/04/05 API остаются
   общедоступными; не реализовано единого закрытого владельца
   допуска Wi-Fi/TCP/TLS.
8. **Boot и supply-chain security**: нет durable generation ledger,
   защиты от replay после reboot/power-cut, реального TLS
   chain/hostname, безопасной защиты Dahua HTTP в LAN,
   подтверждённого Secure Boot/Flash/NVS Encryption/OTA/anti-rollback.
   Никакие рабочие секреты не используются.
9. **SDK worker stack 4096 bytes — только проектная константа**,
   не подтверждена HIL измерением high-water mark. Нельзя
   использовать это как проверенную оценку рабочего HTTP/TLS task.

## Итог и условия следующего этапа

- **NP-06 host model: VERIFIED** в пределах oracle/host review.
- **ESP-IDF v5.5.6 source: COMPILE/LINK ONLY**, реальная задача
  на физическом ESP32-S3 НЕ запускалась.
- **Real task join, callback unregister/quiescence, HTTP/TLS stop/drain:
  NOT VERIFIED.**
- **HIL NOT RUN. PRODUCTION BLOCKED.**

Следующий этап должен спроектировать и проверить независимый
платформенный lifecycle proof или заменить семантику
`WORKER_EXITED` строгим и проверенным `NO_RESOURCE_REFERENCES`
для постоянного worker. Только затем возможен отдельный
HIL-план на лабораторной S3 с тестовым endpoint, без Dahua delete
и без реальных клиентских токенов.
