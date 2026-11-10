# T-201-E — безопасный reconnect: частичная приёмка

2026-10-30. Основание 15dbcbe7ac3090da9305769b576b53228c83220e.
Ветка lab/t201e-sta-safe-reconnect. SDK v5.5.6,
880a203ae603d08a94d06aa01e0d6761958e5e9e, установленное дерево не изменено.
Обязательные документы и исходники T201-B/C/D изучены в этой последовательности
работ; текущая задача продолжает исследование D. Интеграции из app_main нет.

## Подтверждённые факты и свойства SDK

Пути относительно /Users/getapp/esp/esp-idf-v5.5.6. Ссылки и подробный анализ
esp_event приведены также в T201D_STA_EVENT_CORRELATION.md.

| Вопрос | Подтверждённый вывод | Исходник SDK и строки | Остаточная неопределённость |
| --- | --- | --- | --- |
| Старый GOT_IP после disconnect | Post копирует payload; unregister не удаляет запись | components/esp_event/esp_event.c:955–1020 esp_event_post_to; 887–950 unregister | Достижимость конкретного опасного порядка на плате не доказана |
| Корреляция CONNECT/GOT_IP | Payload не содержит attempt ID | components/esp_netif/include/esp_netif_types.h:130–136 | Совпадение указателя/IP не доказывает поколение |
| DHCP при повторном подключении | down останавливает DHCP, выставляет DHCP_INIT, очищает IPv4, опускает link, запускает lost timer | components/esp_netif/lwip/esp_netif_lwip.c:1860–1911 esp_netif_down_api | Будущие WIFI events могут снова поднять интерфейс |
| Запуск DHCP | CONNECTED вызывает up и dhcpc_start при DHCP_INIT | components/esp_netif/esp_netif_handlers.c:35–85 | Старый CONNECTED не имеет нашего source epoch |
| Lease и тот же IPv4 | dhcp_bind обновляет lease/T1/T2 и netif_set_addr; renew/rebind имеют отдельные пути | components/lwip/lwip/src/core/ipv4/dhcp.c:1161–1227, 1236, 1293 | Тот же IPv4 не является идентификатором нового сеанса |
| DHCP stop | dhcp_stop делегирует dhcp_release_and_stop | тот же dhcp.c:1495 | Не очищает esp_event FIFO |
| Генерация IP | DHCP callback сравнивает текущий адрес, обновляет ip_info/old и постит событие; нулевой IP сбрасывает информацию | esp_netif_lwip.c:1435–1499 | Ошибка post только логируется; уведомление может не дойти |
| LOST_IP | Таймер отдельно постит событие | esp_netif_lwip.c:1503–1569 | Маркер в event loop не отменяет будущий timer callback |
| Гарантии очереди | FIFO по постановке, handlers выбираются при dispatch под mutex | esp_event.c:642–740, 955–1020 | FIFO не упорядочивает моменты возникновения событий разных producers |
| TCPIP fence | IPC ждёт callback через mailbox/semaphore либо core lock | esp_netif_lwip.c:212–236; lwip/src/api/tcpip.c:442–468 | Это не fence независимого радио/event producer |
| Безопасный reconnect | Публичный connect предусмотрен SDK; wrapper делегирует internal driver | components/esp_wifi/src/wifi_init.c:526–545; include/esp_wifi.h:474–504 | Полная quiescence источников и bounded время ожидания не установлены |

Особенно важно: событие, возникшее раньше, может быть поставлено позже
из-за планирования producer. Но уже поставленное старое GOT_IP не может
самовольно обогнать FIFO. Поэтому нельзя ни объявить аппаратный ABA доказанным,
ни объявить весь reconnect небезопасным при любом расписании.

## Архитектуры

| Вариант | Оценка и решение |
| --- | --- |
| A: один lifecycle | Предпочтительная будущая основа: меньше аллокаций, нет allocator ABA. Не устраняет stale attempt на неизменном netif. Сам по себе недостаточен |
| B: барьер | Кандидат: закрыть transport gate → разрешить старую попытку → остановить DHCP в TCPIP → FIFO ACK → новый connect. Требуются доказательства отсутствия публикаций старых producers после ACK, bounded deadlines, обработка overflow/ACK failure. Сейчас не реализован |
| C: экспериментальный SDK | Возможный патч: source epoch должен захватываться при создании попытки/работы и переноситься через Wi-Fi→TCPIP→IP payload; таймеры должны хранить свой epoch. Просто читать текущий epoch при post неправильно. Потребуются изменения ABI, всех IP producers, vendor merge/rebase и тесты rollback. Без доступа к происхождению внутренних driver events patch netif alone недостаточен. Копия и патч не создавались |
| D: защита T201-D | Выбрана для текущей частичной приёмки: неподтверждённый reconnect не включён |

Это отсутствие достаточного доказательства в исследованном наборе, а не
доказательство невозможности построить reconnect на публичных API.

## Проект автомата до реализации reconnect

| Состояние/событие | Источник и актуальность | Действие/следующее состояние |
| --- | --- | --- |
| DISABLED/start | Owner, первый lifecycle | STARTING (логическая фаза), запрет транспорта |
| STARTING/STA_START | Wi-Fi, старый START возможен вне clean-boot ownership | Первый CONNECTING; повторный lifecycle запрещён |
| CONNECTING/GOT_IP | lwIP, pointer не является source ID | Первый сеанс по контракту clean boot → ONLINE; новый сеанс пока запрещён |
| ONLINE/DISCONNECTED | Wi-Fi, может быть запоздалым | Инвалидировать сессии в worker, RECOVERY_PENDING (текущий WAITING) |
| ONLINE/LOST_IP | TCPIP timer, может быть старым | RESET_LINK, закрыть сессии, disconnect, RECOVERY_PENDING |
| RECOVERY_PENDING/старые IP, дубликаты | SDK | Не разрешать ONLINE; дубликат disconnect не продлевает backoff |
| RECOVERY_PENDING/барьер доказан | Будущий ACK с идентичностью операции | RECONNECTING после backoff; переход пока НЕ реализован |
| RECOVERY_PENDING/retry deadline | Owner | Текущий вариант D → FAULTED до второго connect |
| Любое/overflow или ошибка cleanup | Callback/owner | FAULTED, запрет дальнейшего retry, ресурсы в карантине при cleanup error |
| FAULTED/reboot | Внешнее контролируемое действие | Новый clean boot; автоматического reboot нет |

ONLINE означает только IPv4 readiness, не доступность Dahua/DNS/интернета/Telegram.
Сейчас инвалидация выполняется при обработке worker, не мгновенно при физическом
обрыве. До pump has_ip может отражать прежний ONLINE. Это существующее ограничение,
которое нельзя скрывать под словом «немедленно»; будущему gate нужен отдельный
дизайн атомарного запрета и bounded latency без блокирования callbacks.
Backoff 1/2/4/8/300 s ограничивает задержку, а сам pure SM не ограничивает общее
число попыток. Сейчас сервис ограничивает их одной. Для будущего reconnect нужно
отдельно определить исчерпание бюджета и политику длительного восстановления.

## Независимые тестовые критерии

Список ниже — oracle для будущего алгоритма, не заявление о выполнении HIL.
H — существующая host-проверка ограниченного контракта; P — запланировано,
требует модели SDK/или HIL. Успешный запрет retry НЕ является recovery PASS.

| № | Сценарий | Ожидаемый результат | Доказательство сейчас |
| --- | --- | --- | --- |
| 1 | Первое подключение | Один IP_READY | H |
| 2 | Потеря в CONNECTING | Не ONLINE | H |
| 3 | Потеря ONLINE | Закрыть сессии | H |
| 4 | Роутер восстановился | Новый действительный сеанс | P, сейчас BLOCKED |
| 5 | Неверный пароль | Не ONLINE, бюджет попыток | P, mock connect error не проверяет пароль |
| 6 | Нет DHCP | Не ONLINE | H timeout; реальный DHCP P |
| 7 | DHCP timeout | Disconnect, запрет транспорта | H |
| 8 | Несколько отключений | Нет повторного close/ложного ONLINE | H дубликаты; восстановление P |
| 9 | Тот же IPv4 | Подтвердить новое поколение | P |
| 10 | Новый IPv4 | Инвалидировать старые сессии | H ip_changed; реальный lease P |
| 11 | LOST без disconnect | RESET_LINK | H |
| 12 | Старый IP до retry | Отбросить | H |
| 13 | Старый IP после retry | Отбросить по доказанной корреляции | P; сейчас retry запрещён |
| 14 | Старый IP после START | Не ложный ONLINE | P; повторный lifecycle запрещён |
| 15 | Тот же netif | Не считать pointer поколением | H запрет; reconnect P |
| 16 | Другой netif | Отбросить | H |
| 17 | Duplicate GOT_IP | Один IP_READY | H |
| 18 | Поздний disconnect | Безопасная деградация | H дубликаты; межпоколенный P |
| 19 | Поздний LOST | Не открыть транспорт | H после stop; межпоколенный P |
| 20 | Задержка event task | Не ложный ONLINE при допустимом FIFO | P |
| 21 | Overflow | FAULTED | H |
| 22 | connect error | Не ONLINE, контролируемый отказ | H |
| 23 | disconnect error | FAULTED, без retry/double free | Новый H |
| 24 | stop error | Карантин | H |
| 25 | DHCP stop error | Карантин | H |
| 26 | Partial free | Не повторять destructor | H |
| 27 | Повторный stop | Идемпотентность | H |
| 28 | Init после FAULTED | Отказ до SDK calls | H |
| 29 | Callback после удаления | Не обращаться к free targets | H retained callback; реальный scheduler P |
| 30 | Event post OOM | Не разрешить ложную готовность | P: SDK post может только логировать потерю; наш callback не аллоцирует |
| 31 | ≥10000 событий | Инварианты автомата | H 20000 pure SM, не SDK lifecycle |
| 32 | Много recoveries | Корреляция и bounded RAM | P; 1000 запрещённых restart не эквивалентны |
| 33 | Границы timeout | До deadline ждать, на deadline отказ | H |
| 34 | Double free | Ноль повторных frees | H счётчики |
| 35 | UAF | Ноль диагностик | H очередь ASan; netif static mock, SDK P |
| 36 | Сокеты при потере | Close/reset notice | H уведомления; реальные сокеты P |

## Реализация и выполненные проверки

Production source не изменён. Добавлена инъекция ошибки esp_wifi_disconnect
и отдельный тест: на DHCP deadline ожидаются FAULTED, один connect/disconnect/stop,
нулевой IP_READY от позднего GOT_IP и отсутствие повторного free.
Сохранены все latches, RAM-only/nvs_enable=0, WPA2/PMF, очередь и owner contract.
Результаты запуска см. STATUS.md; логи /tmp/t201e-host.log и /tmp/t201e-build.log.
Полная офлайн-приёмка reconnect НЕ достигнута.

## Конкретный HIL-план и следующий этап

Нужны отдельное разрешение на тестовую S3 и изолированная AP без Dahua,
синтетические credentials только в RAM. Установленный SDK не менять:
инструментировать отдельную копию и отдельный диагностический target без
изменения production app_main. Сохранять event sequence, source/queue/dispatch
время, task/core, attempt, hash адреса netif, IP и ACK sequence без секретов.

1. Задерживать dispatch управляемым тестовым gate, сохраняя WDT. Захватывать
   GOT_IP перед disconnect, в ходе TCPIP down и после ACK. Проверять реальные
   FIFO ограничения; невозможные перестановки не выдавать за SDK-поведение.
2. Отключать AP в CONNECTING и ONLINE, включать через 1/10/60/300 s.
   Проверять DHCP silence, wrong-password, тот же/новый lease, renew/rebind.
3. Отдельно проверять future LOST timer и старые CONNECTED после кандидата
   барьера; любой late producer должен запрещать признание барьера достаточным.
4. Инжектировать event post OOM/full, ACK timeout, connect/disconnect/stop/DHCP
   errors. Требовать закрытый transport gate, отсутствие второго cleanup.
5. После доказательства барьера — минимум 1000 recovery циклов и 10000 событий,
   heap poisoning/integrity, min heap, stack watermark, WDT, длительный прогон.
   При каждом ONLINE проверять source attempt и живой IP, а доступность
   DNS/Dahua/Telegram учитывать отдельными transport states.
6. Не считать отсутствие гонки за N прогонов математическим доказательством.
   Сопоставить трассы с моделью всех producers и доказательством их quiescence.

Следующий этап: proof-oriented prototype A+B в изолированном target;
не снимать connect_used в production до выполнения доказательных обязательств.
