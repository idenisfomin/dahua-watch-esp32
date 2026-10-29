# T-201-B — проверяемая инициализация и остановка STA

Дата: 2026-10-30. Офлайн-разработка от `e648817`, ветка
`lab/t201b-sta-init-recovery`. ESP-IDF v5.5.6,
SHA `880a203ae603d08a94d06aa01e0d6761958e5e9e`; локальное дерево SDK чистое.

**Результат:** убран аварийный convenience helper и исправлена очистка при
возвращаемых ошибках. Полностью неаварийный путь на неизменённом SDK НЕ
подтверждён: ниже перечислены конкретные блокеры. В `app_main` сервис не вызван.

## Исследование SDK

Пути ниже относительно установленного `~/esp/esp-idf-v5.5.6`.

| Файл / функция | Подтверждённое поведение и следствие |
| --- | --- |
| `components/esp_wifi/src/wifi_default.c`, `esp_netif_create_default_wifi_sta` | `assert(netif)` после new; `ESP_ERROR_CHECK` после attach и регистрации default handlers. Возвращаемый отказ превращался в abort. Helper больше не вызывается. |
| Там же, `esp_netif_attach_wifi`, `create_and_attach` | Глобальная STA-ссылка публикуется ДО выделения glue driver. Даже неуспешный attach требует clear. При OOM `esp_wifi_create_if_driver` возвращает NULL/ESP_FAIL. |
| `components/esp_wifi/src/wifi_netif.c`, `wifi_driver_start`; `components/esp_netif/lwip/esp_netif_lwip.c`, `esp_netif_attach` | Attach записывает driver handle ДО post_attach; post_attach вызывает `esp_netif_set_driver_config`. Для валидных аргументов этот setter не аллоцирует и возвращает OK; при отказе post_attach сохранённый handle доступен для clear. |
| `wifi_default.c`, `set_default_wifi_handlers` | Проверяет каждую регистрацию STA/AP/IP и shutdown handler, при отказе запускает rollback. Ошибки unregister в rollback игнорируются. Сервис вызывает clear и при неуспешной регистрации. |
| Там же, `esp_wifi_clear_default_wifi_driver_and_handlers`, `disconnect_and_destroy` | Обнуляет глобальные ссылки, снимает default handlers, очищает driver config и освобождает glue driver. Освобождение driver выполняется даже если setter вернул ошибку: повторять clear после ошибки опасно. |
| `wifi_netif.c`, `esp_wifi_destroy_if_driver` | Игнорирует ошибку снятия RX callback. Надёжность quiescence зависит от успешного `esp_wifi_stop`; при его отказе сервис не трогает glue/netif. |
| `esp_netif_lwip.c`, `esp_netif_new_api` | Проверяет несколько calloc, освобождает предшествующие объекты при отказе. NULL не различает OOM, неверный config и duplicate key. Но результат `esp_netif_add_to_list_unsafe` игнорируется. |
| `components/esp_netif/esp_netif_objects.c`, `esp_netif_add_to_list_unsafe` | Ещё один calloc может вернуть NO_MEM; new способен вернуть объект, отсутствующий в списке. Это отдельный SDK-дефект/риск OOM, не покрываемый одним NULL-check. |
| `esp_netif_lwip.c`, `esp_netif_start_api` | Два `ESP_ERROR_CHECK`: sanity check и `esp_netif_lwip_add`. Стандартный STA_START → wifi_start → esp_netif_action_start достигает этого кода. Замена create helper не устраняет данный runtime abort. |
| Там же, `esp_netif_lwip_ipc_call_msg`; `components/lwip/lwip/src/api/tcpip.c`, `tcpip_send_msg_wait_sem` | Требуется живой и заранее инициализированный lwIP. Assert на неинициализированных semaphore/mailbox; результат IPC не всегда передаётся наружу. Вызовы могут блокироваться без конечного тайм-аута. |
| `components/esp_event/esp_event.c`, `esp_event_handler_unregister_with_internal` | Из owner task успешный unregister берёт mutex event loop и синхронизируется с выполняющимся callback. Путь из самого event callback отличается (deferred removal), поэтому stop оттуда запрещён контрактом. |
| `components/esp_event/default_event_loop.c` | Отсутствующий default loop даёт INVALID_STATE; loop нельзя удалять параллельно с сервисом. |
| `components/esp_wifi/src/wifi_init.c`, `esp_wifi_init`, `wifi_deinit_internal` | Ошибка внутреннего rollback только логируется; возвращается исходная ошибка init. Публичный deinit при `s_wifi_inited=false` возвращает NOT_INIT и не доказывает освобождение частично созданного driver. Поэтому отказ init фиксирует FAULTED и запрещает новый start. |
| `esp_netif_lwip.c`, `esp_netif_destroy` | void API скрывает результат IPC. Нельзя доказать успешное уничтожение только по возврату этой функции. |

## Процедура и ресурсы

Предусловия: один owner task, эксклюзивное владение Wi-Fi/STA/default handlers,
живые lwIP и default event loop, отсутствие параллельного внешнего init/deinit.
Notification callback не должен повторно вызывать API сервиса.

Создание: queue(16) → `esp_netif_new(ESP_NETIF_DEFAULT_WIFI_STA)` → attach
→ default handlers → wifi_init (`nvs_enable=0`) → `WIFI_STORAGE_RAM`
→ STA mode → config (WPA2 minimum, прежний PMF) → три instance handlers → start.
Локальный `wifi_config_t` затирается после set_config, включая ошибку.

Очистка: `active=false`, атомарно запретить события, инвалидировать сессии
через CLOSE_SOCKETS при ONLINE → stop (также после частичного start)
→ unregister LOST_IP, GOT_IP, WIFI → clear default handlers/glue
→ остановить DHCP → deinit driver → destroy netif → удалить queue.
Флаг владения/handle сбрасывается только после успеха соответствующего шага.

| Отказ | Уже создано | Очистка / повтор |
| --- | --- | --- |
| Queue NULL | Только callback/context | Сбросить callback/context; новый явный start допустим |
| Netif NULL | Queue | Освободить queue; вернуть NO_MEM (NULL неоднозначен); новый явный start допустим |
| Attach, любой не-OK | Queue, netif, возможно опубликованный glue | Обязательно clear, DHCP stop, destroy netif, queue; повтор только после успешной очистки |
| Default handler registration, не-OK | То же, возможно часть handlers | SDK rollback плюс clear; затем destroy/queue; ограничения скрытых SDK ошибок выше |
| wifi_init, не-OK | Queue/netif/glue/handlers, неопределённое внутреннее состояние SDK | FAULTED; очистить доступные внешние ресурсы; не вызывать заведомо ненадёжный повтор init/deinit. Остаточный внутренний риск явно сохранён |
| storage / mode / config, не-OK | Инициализированный driver | Без stop ещё не запущенного driver; снять handlers/glue, DHCP, deinit, destroy, queue |
| Любая из 3 instance registrations | То же + 0–2 instance handlers | Снять только успешно зарегистрированные; далее обычная очистка |
| start, не-OK | Всё, возможно частично запущенный driver | Попытка stop, затем обычная очистка |
| Overflow / неожиданный STOP | Активный сервис | FAULTED, закрытие сессий, обычная очистка; restart запрещён |
| stop / instance unregister / clear / DHCP stop / deinit, не-OK | Зависит от точки остановки | Немедленный FAULTED, сохранить оставшиеся handles/queue/netif; не вызывать нижележащие destructors |

`ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED` считается успешной остановкой DHCP.
`wifi_sta_service_cleanup_error()` отдельно возвращает первую ошибку очистки;
start сохраняет исходный код ошибки. Повторный stop после успешной очистки — OK.
После неуспешной очистки — тот же код без новых SDK вызовов. Никакого
автоматического reboot, бесконечного cleanup retry или init retry нет.

**Карантин не означает освобождение памяти:** оставшиеся ресурсы удерживаются
до внешнего восстановления/перезапуска, чтобы исключить UAF и повторное
освобождение частично разрушенного объекта. При отказе stop радио может ещё
работать; сервис не заявляет его остановленным. Новые start/pump запрещены,
late callbacks отвергаются через атомарный gate. Повторные вызовы не наращивают
число ресурсов. Это ограниченная деградация, а не гарантия отсутствия утечек SDK.

## DHCP и конкурентность: границы доказательств

Default config сохраняет DHCP client. Стандартные handlers нужны для MAC/RX,
netif start/connect/disconnect и DHCP. Простое удаление handlers сломало бы
получение IP. После снятия стандартных handlers явно вызывается dhcpc_stop:
асинхронный STA_STOP мог ещё не обработаться. Destroy выполняет dhcp_cleanup
и удаление из lwIP. IP-lost timer проверяет netif через список активных объектов
до dereference; но повторное использование того же адреса новым netif создаёт
ABA-риск после быстрого stop/start (интервал сейчас 120 секунд).

У SDK clear глобальная ссылка меняется до снятия handlers. Синхронизация
owner callbacks подтверждена исходником unregister, но конкурентное изменение
SDK static pointers и его игнорируемые unregister/RX ошибки не позволяют
объявить полную гарантию безопасности всех interleavings. Тест late callback
проверяет наш gate/очередь; он не моделирует настоящий двухъядерный scheduler,
внутренние default handlers, pending SDK events после нового start или RX DMA.

## Отклонённые альтернативы и проверяемое продолжение

- `esp_netif_create_wifi`: также содержит assert и не проверяет attach.
- Отключить assertions/обойти ошибки: скрывает повреждение состояния.
- Переписать default handlers поверх публичных action API: start_api всё равно
  аварийный, а часть Wi-Fi glue использует private API; не решает проблему.
- Продолжать free после неуспешного stop/unregister: риск callbacks в удалённую queue/netif.
- Безусловно повторять cleanup: clear способен освободить driver до ошибки.

Для полного решения нужен отдельный проверяемый патч/fork SDK либо версия с
подтверждённым исправлением: возврат ошибок start_api вместо abort;
проверка list insertion и IPC; транзакционный rollback new/init;
синхронизированное удаление default/RX callbacks с проверяемым статусом;
отмена IP-lost timer до освобождения. Каждый allocation/registration/IPC отказ
нужно инжектировать в **реальный исходник SDK**, проверять return/heap/list/handlers
и отсутствие panic на S3. Подмена этих функций mock не является такой проверкой.
SDK этой задачей не менялся. Production activation остаётся заблокированной.

## Реально выполненные проверки

Из `firmware/esp32s3`:

- `WIFI_STA_SANITIZERS=1 sh tests/host/run_wifi_sta_service.sh` — PASS:
  queue/netif OOM, attach, partial default registration, wifi_init,
  storage/mode/config, 3 user registrations, start; прежние backoff/PMF/WPA2,
  IP/session/timeout/overflow проверки; повторный stop и late callbacks,
  включая доставку во время unregister; 7 независимых процессов для ошибок
  stop, каждого unregister, clear (частично destructive), DHCP stop, deinit.
  ASan/UBSan не сообщили ошибок. Карантин проверяется счётчиками как намеренно
  удерживаемый ресурс, а не выдаётся за освобождённую память.
- Host regression: `run_wifi_link_state.sh` (ASan/UBSan, 20000 событий),
  `run_wifi_retry.sh`, `run_snapshot.sh`, `run_default_auth.sh`,
  `run_rpc2.sh` (ASan/UBSan), `run_https_adapter.sh`, `run.sh`, `run_t104d.sh` — PASS.
- `clang --analyze -std=c11 -D_DARWIN_C_SOURCE -Wall -Wextra -Werror
  -I main -I tests/host/wifi_stubs -Xanalyzer -analyzer-output=text
  main/wifi_sta_service.c main/wifi_link_state.c main/wifi_retry.c` — exit 0,
  без диагностик. Анализ с host ABI, не анализ закрытых Wi-Fi библиотек.
- ESP-IDF `idf.py reconfigure`, `idf.py build`, `idf.py size` — PASS.
  Образ 204720 байт; STA object компилируется, неиспользуемые функции могут
  исключаться из итогового образа, поскольку app_main их не вызывает.
- `git diff --check` — PASS; app_main, C3 и конфигурация безопасности не менялись.

На физической S3 остаются: allocation failures внутри SDK, конкуренция RX/stop,
default handler teardown, DHCP/IP-lost timer и быстрый restart, watchdog,
heap/stack и отключение AP. Ни плата, ни реальные credentials, ни Dahua не
использовались; Flash/eFuse, push и merge не выполнялись.
