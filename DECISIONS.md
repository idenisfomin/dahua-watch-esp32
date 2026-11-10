# DECISIONS — журнал архитектурных решений
Дата первого набора: 2026-10-29.
Формат: ID / статус / контекст / решение / последствия. Эти решения не доказывают готовность реализации.

## ADR-001 — документация располагается в корне репозитория
Статус: принято для документации.
Решение: AGENTS.md, PRD.md, ARCHITECTURE.md, TASKS.md, DECISIONS.md, STATUS.md — в /Users/getapp/Projects/dahua-watch-esp32.
Причина: корневой AGENTS.md охватывает как существующие C3-папки, так и будущий код S3. Папка «project/» в схеме понимается как корень проекта.
Следствие: документы не хранятся в отдельном подкаталоге, чтобы не потерять область действия инструкций.

## ADR-002 — новая аппаратная цель ESP32-S3-N16R8
Статус: принято как целевая платформа, аппаратная верификация ожидается.
Причина: планируется установка клиентам и запас памяти/Flash для защищённой версии.
Данные: на физической плате ESP32-S3-N16R8 диагностикой esptool 5.6.0 подтверждены ESP32-S3 rev v0.2, Flash 16 МБ Quad SPI (3.3V); 8 МБ PSRAM сообщает информация о чипе, но чтение/запись памяти ещё не тестировались. Проверка выполнена без изменения Flash/eFuse.
Следствие: новый ESP32-S3 проект, новые partition table, настройки PSRAM, OTA и eFuse; параметры C3 не копировать без проверки.

## ADR-003 — разработка production-версии на ESP-IDF
Статус: целевое архитектурное решение, не реализовано.
Причина: требуется контролируемая сборка и документированные security features Espressif.
Альтернатива: Arduino-скетчи удобны для быстрого прототипирования, но текущее приложение не подтверждает требуемую защиту.
Следствие: выбрать и закрепить конкретную версию ESP-IDF после проверки совместимости; C3-прототипы сохранять для сравнения поведения.

## ADR-004 — мониторинг по умолчанию; удаление отдельно
Статус: принято.
Причина: ошибка API, baseline или allowlist может привести к блокировке доступа к Dahua.
Решение: alert-only режим активен первым, auto-delete нельзя включить автоматически; необходимы отдельное разрешение и тестовый протокол.
Следствие: политика fail-closed для любых destructive actions. Даже разрешённый механизм отключается при сомнительном состоянии данных.

## ADR-005 — сетевой периметр без входящих соединений
Статус: принято как требование.
Решение: ESP32 инициирует HTTPS Telegram и локальное соединение к Dahua; интернет не должен иметь входящего доступа к плате.
HTTP Dahua допускается только как документированное исключение при отсутствии проверенного HTTPS, в сегментированной сети с ACL.
Последствия: VLAN/ACL не устраняют криптографический риск MITM; клиенты должны знать об остаточном риске.

## ADR-006 — защищённое хранение и цепочка доверия как критерии production
Статус: принято как цель, не реализовано.
Решение: отдельные per-device/per-customer секреты, NVS Encryption, Secure Boot v2, Flash Encryption, signed OTA, rollback и управляемый anti-rollback.
Последствия: eFuse и production-lockdown могут необратимо ограничить восстановление; сначала стенд, отдельная тестовая плата и отдельное разрешение. Приватный ключ подписания хранится вне устройства.

## ADR-007 — обслуживание только при физически разрешённой операции
Статус: принято как требование, способ активации TBD.
Решение: запретить постоянный общедоступный конфигурационный интерфейс, особенно USB-команды изменения секретов и allowlist.
Последствия: нужно проверить реальные кнопки, USB и GPIO платы, выбрать безопасный maintenance flow и способ восстановления.

## ADR-008 — Git только после инвентаризации секретов
Статус: принято.
Причина: текущая папка не является Git-репозиторием и содержит полный дамп Flash, build artifacts и журналы.
Решение: первым делом .gitignore и аудит данных, затем выборочное добавление безопасных исходников/документов.
Последствия: не выполнять git add . до аудита; созданные документы пока не коммитить.

## Официальные источники для ревизии решений
https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/flash_psram_config.html
https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/secure-boot-v2.html
https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/storage/nvs_flash.html


## ADR-009 — зафиксирован ESP-IDF v5.5.6 для лабораторного S3

Дата: 2026-10-29. Статус: принят для лабораторной сборки; HIL отсутствовал на момент исходного решения, затем выполнен (см. STATUS.md).

Решение: использовать официальный ESP-IDF tag `v5.5.6` (bugfix release
от 2026-10-16), SHA SDK `880a203ae603d08a94d06aa01e0d6761958e5e9e`, отдельно от основного Git-репозитория, с Python 3.11
и только target esp32s3. Тег и SHA сверены на Mac после загрузки 23 submodules. Это выбранная baseline-версия, не обещание отсутствия уязвимостей.

Альтернатива: v6.1 — более новый релиз с изменениями API и маршрута установки
(EIM). Для первой миграции C3 → S3 приоритет у консервативной версии v5.5.6;
переход на новую major-line потребуется отдельно оценить перед production.

Исходная прошивка T-101 только выводила диагностические метрики.
На этапе T104-A/B позднее активировали PSRAM в отдельной лабораторной сборке.
eFuse, Secure Boot, Flash Encryption, OTA и GPIO не активировались.
Источники:
- https://github.com/espressif/esp-idf/releases/tag/v5.5.6
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/get-started/linux-macos-setup.html


## ADR-010 — лабораторная инициализация 8 МиБ Octal PSRAM

Дата: 2026-10-29. Статус: **принято и подтверждено на одной тестовой плате**, только для лабораторной диагностики T104-A/B.

Решение: `esp_psram` в `PRIV_REQUIRES`; `CONFIG_SPIRAM_MODE_OCT=y`, `CONFIG_SPIRAM_TYPE_AUTO=y`, `CONFIG_SPIRAM_SPEED_40M=y`,
`CONFIG_SPIRAM_BOOT_INIT=y`, `CONFIG_SPIRAM_MEMTEST=y`, `CONFIG_SPIRAM_USE_CAPS_ALLOC=y`;
без автоматического переноса стеков и без `SPIRAM_IGNORE_NOTFOUND`.
Причина: независимый вывод чипа и фактическое обнаружение 8-МБ AP PSRAM на ESP32-S3; консервативная частота для первого запуска.

Доказательства: ветка `codex/t104-a-psram`, исходный коммит `b0acdd7`,
сборка из чистой конфигурации и дополнительный HIL:
двукратный `SPI SRAM memory test OK`, 8 МиБ при 40 МГц, свободный PSRAM heap,
успешная проверка бинарника в Flash. Подробности и ограничения — `STATUS.md`.

Последствия: отдельные многопаттерновые тесты, тесты аллокации/фрагментации,
длительная стабильность и профиль internal heap/stack по-прежнему необходимы.
Это решение не включало ни security eFuse, ни OTA/partition table.


## ADR-T202 — read-only RPC2 и запрет автоматического HTTP fallback

Дата: 2026-10-29. Отдельная RPC2 state machine с внедряемым
транспортом и обязательной проверкой полноты/ID/сессии.
Для ESP-IDF реализован HTTPS-only adapter с CA и hostname check;
в общей сети XVR HTTP + MD5 Default создают риск MITM и
офлайн-подбора. Прямой перенос C3 HTTPClient без защиты
отклонён. Неподтверждённые списки пользователей не
обновляют baseline. Auto-delete отсутствует.

Реальный интеграционный HIL и secure provisioning не выполнены.


## ADR-T201 — отдельная детерминированная Wi-Fi state machine

Дата: 2026-10-30. Решение: не подключать Wi-Fi к `app_main`
до защищённого provisioning. Сначала автономный C11
автомат с однозначными командами для будущего event worker:
CONNECT, DISCONNECT, CLOSE_SOCKETS, RESET_LINK,
IP_READY, IP_CHANGED. Разделение событий не допускает
блокирующего RPC2 из ESP-IDF event callbacks.

Причины: ограниченная внутренняя DRAM/stack, отсутствие
хранилища секретов, необходимость тестировать тайм-ауты,
отказы и duplicate events без доступа к физической плате.
Нет доказательств работоспособности на настоящей
ESP32-S3 без отдельного HIL.


## ADR-T201-B — Wi-Fi STA с RAM-only настройкой и fail-stop

Дата: 2026-10-30. До завершения provisioning Wi-Fi driver
подготовлен отдельно от app_main, не содержит cred и не
самозапускается. Зависимость — ESP-IDF v5.5.6.
WIFI_STORAGE_RAM обязательно до set_config, default
Flash storage не допускается. В обработчиках событий —
только nonblocking queue, драйвер и Dahua не вызываются.
Worker сериализует переходы; overflow означает
нештатный отказ, а не потерю события без последствий.
Default helper netif может аварийно завершить программу —
известный блокер production-grade error recovery.

Альтернатива «быстро записать SSID/PSK в sdkconfig/NVS
и прошить» отвергнута как несовместимая с FR-08/SEC-07.
Реальные сетевые и security HIL потребуют нового разрешения.

## ADR-T201-B2 — проверяемые STA API и карантин после ошибки очистки

2026-10-30: convenience create/destroy заменены явными официальными API
ESP-IDF v5.5.6. Владение снимается только после подтверждённого успеха;
ошибка cleanup фиксируется отдельно и запрещает повторные destructors/start.
Оставшиеся ресурсы удерживаются в FAULTED, автоматического reboot нет.
Ошибка wifi_init также запрещает retry: внутренний rollback SDK непрозрачен.
Сохранены DHCP, RAM storage, WPA2/PMF, bounded queue и прежняя link state machine.
`nvs_enable=0` дополнительно отключает NVS в конфигурации Wi-Fi driver.
Отказ от assert в wrapper не устраняет ESP_ERROR_CHECK в start_api, скрытые
ошибки IPC/rollback и гонки SDK; отключение assertions и подмена helper другим
asserting helper отклонены. [Аудит и проверяемый план SDK](docs/T201B_STA_INIT_RECOVERY.md).


## ADR-T201-C — указатель netif недостаточен как идентификатор подключения

Дата: 2026-10-30. Репродуктор T-201-C с одинаковым адресом netif
после stop/start принимает запоздалый GOT_IP и возвращает
ложный ONLINE. Нельзя принимать pointer equality за
проверку генерации подключения. Выбран блокирующий статус,
а не маскировка теста либо недоказанное исправление.
Нужны анализ событий ESP-IDF и физическая HIL проверка.
Детали: docs/T201C_STA_LIFECYCLE_FAULTS.md.


## ADR-T201-D — один lifecycle и одна попытка подключения до доказанной корреляции

2026-10-30. Принято как временное лабораторное fail-closed ограничение (вариант C).
ESP-IDF v5.5.6 unregister синхронизирует текущий callback, но не очищает FIFO;
GOT_IP не несёт source generation. Локальный epoch не является исправлением.
FIFO/порядок STA_START не позволяют считать mock ABA доказанным на железе.
Полный барьер производителей/таймеров пока не доказан.

Сервис разрешает один опубликованный lifecycle и один esp_wifi_connect за boot;
после stop или при наступлении второй попытки — FAULTED, без автоматического
reboot. Backoff/DHCP state machine не изменена, но FR-01 reconnect намеренно
заблокировано. Ранний queue/netif allocation failure до публикации STA допускает
повтор по исходному контракту SDK. Реальные SDK cleanup/HIL остаются блокерами.
[Доказательства и альтернативы](docs/T201D_STA_EVENT_CORRELATION.md),
[отдельный code/security review](docs/T201D_STA_EVENT_CORRELATION_REVIEW.md).


## T-201-E — частичная приёмка, reconnect BLOCKED (2026-10-30)

Исследован reconnect без пересоздания netif: esp_netif_down_api останавливает
DHCP и сбрасывает IPv4, но полного доказательства прекращения старых producers
до барьера нет. Выбран вариант D: сохранить T201-D; production source не менялся.
Добавлен негативный host-тест ошибки disconnect на DHCP deadline.
Все host runners (T201-C/D/E, STA, state machine 20000 событий, retry,
snapshot, MD5, RPC2 с ASan/UBSan, HTTPS, T104-C/D1) завершились успешно.
T201-C/D/E и STA проверены ASan/UBSan. Clang Analyzer: 0 диагностик.
idf.py reconfigure/build/size: exit 0, bin 204720 bytes, DIRAM 59843 bytes,
80% app partition свободно. Логи /tmp/t201e-host.log, /tmp/t201e-build.log;
новый disconnect-error тест дополнительно выполнен в T201-C runner.

FR-01, immediate transport gate, post OOM и безопасный reconnect остаются
блокерами. Восстановление после возвращения AP не проверено и не реализовано.
Матрица 36 критериев отделяет host evidence от невыполненных HIL сценариев.
Следующий этап — изолированный prototype A+B с доказательством quiescence;
SDK patch только в отдельной копии, если public API окажутся недостаточными.
[Исследование и HIL-план](docs/T201E_STA_SAFE_RECONNECT.md),
[самопроверка code/security](docs/T201E_STA_SAFE_RECONNECT_REVIEW.md).
T-201 остаётся IN_PROGRESS. Плата, Wi-Fi, Dahua, app_main, C3, SDK,
Flash/NVS/eFuse не затрагивались; push/merge не выполнялись.


## T-201-F — исследовательский прототип, IN_PROGRESS (2026-10-31)

Marker-only отвергнут: delayed old GOT после ACK/new connect даёт false ONLINE.
Изолированная tagged/quiescent модель выполнила 3000 reconnect и >30000 событий;
это условная liveness модели, не public SDK guarantee. Production guards сохранены.
ASan/UBSan/Clang и все запущенные регрессии PASS; IDF reconfigure/build/size exit 0,
bin 204720 bytes. HIL не выполнялся. Настоящая concurrent admission транспорта,
SDK lifetime и часть отдельных fault сценариев остаются BLOCKED.
Не отмечать T-201 завершённой. Следующий этап — закрытие этих пробелов модели,
затем отдельно разрешённый diagnostic HIL. SDK/app_main/C3 не изменены.
[Отчёт](docs/T201F_STA_EVENT_BARRIER_PROTOTYPE.md),
[самопроверка](docs/T201F_STA_EVENT_BARRIER_REVIEW.md).


## ADR-T201-G — отдельный проект, постоянно закрытый diagnostic transport

2026-10-31. Отдельный ESP-IDF project вместо флага в production. Наблюдение
Wi-Fi/IP не разрешает RPC2/Telegram. Controller attempt не source epoch.
Host mutex gate проверен TSan, но не переносится в event callback: он может ждать.
Firmware gate остаётся отключённым до FreeRTOS admission/cancel доказательства.
Callbacks/driver resources удерживаются до reboot, повторный init не разрешён;
это diagnostic инструмент, не production cleanup. PHY calibration NVS storage
выключено дополнительно к RAM-only Wi-Fi. Подробности в T201G отчёте.


## ADR-T201-G1 — общий controller TU, проверяемая инициализация и retention

2026-10-31. Firmware/host используют один controller.c. SDK stubs воспроизводят
публичный контракт и ошибки; private state проверяется включением реального TU
в host test, без второй реализации автомата. Каждый сценарий отдельный процесс.
Nullable new/attach/default handlers вместо assertion-prone helper; после
частичного отказа запрещён retry, resources retained, никаких недоказанных free.
CAS dropped, deadline-first обработка, strict UART framing/parser. Bounded error
buffer вместо включения всех SDK logs. Transport постоянно CLOSED; snapshot не
source identity. Hardware activation и production reconnect не разрешены.

## ADR-T201-G1.1 — проверка фазы до изменения диагностических flags

2026-10-31. Недопустимые CONNECTED/GOT учитываются как наблюдение O_IGNORED,
но original record логируется с phase_allowed=0. STOP/DISCONNECT очищают link/IP
до SDK. Новое TERMINAL_STOPPED не вводится: initialized необратим в lifecycle,
started=false после успешного STOP блокирует CONNECT; FAULTED sticky.
Дубликаты активной сессии допустимы. Phase filter не source epoch, новый явный
CONNECT не доказывает происхождение последующего GOT. Gate CLOSED, SDK/C3/
production без изменений. [Обоснование и тест-first evidence](docs/T201G11_LATE_WIFI_EVENTS.md).

## ADR-FR01 — отделить proof, bounded recovery policy и сетевую готовность

2026-11-02. A/B не включаются без source/producer proof; ACK/phase/IP snapshot
недостаточны (контрпример на настоящем G1.1 controller). C выбран лишь запасным
кандидатом для offline policy: full reset прерывает старые software execution roots,
но не решает credentials continuity, ledger crash consistency, shutdown hang или
transport cancellation. Эти предпосылки нельзя заменить bool mock и назвать HIL PASS.

Один расходуемый permit на boot, максимум6 в доверенной серии, запись до connect,
backoff5..160s+jitter<=25%, максимум300s; missing/corrupt ledger fail-closed,
никакого refill от GOT/ACK/boot. Конечный budget явно ограничивает liveness.
Изолированный compile target использует ту же policy C; существующие controllers
и production guards не меняются. Нет NETWORK_VALIDATED/open transport до отдельного
доказательства и integration decision. [Обоснование](docs/FR01_RECOVERY_ARCHITECTURE.md).

## ADR-FR01-P2 — возобновляемый slow budget и раздельные proof obligations

2026-11-02. Пожизненный budget6 P1 оставлен историческим экспериментом; новый
P2 выдаёт один slot после30min+jitter0..5min непрерывного uptime каждого boot,
после successful reserve/readback. Отсутствие AP не исчерпывает бюджет навсегда;
время выключенного питания не учитывается, fast burst не возобновляется от GOT.
Storage corruption/cleanup failure отделены от временного cooldown и требуют
maintenance. Частые resets могут отложить recovery; SLA не утверждён.

Один versioned blob — кандидат ledger backend; не multi-key transaction.
Host two-slot journal не копирует NVS internals. CRC/sequence не anti-rollback;
в этой версии nvs_commit no-op, failed set может уже сохранить новый blob.
Новые credentials/NVS mechanisms не включать без provisioning/security решения.

Drain — single owner,8 slots и epoch/serial ticket; revoke/admit/completion
линеаризуются у owner. Cancellation intent не retirement; BLOCKED sticky.
Ни DRAINED, ни ledger PERMIT не разрешают реальный reboot: adapters и композиция
отсутствуют, esp_restart handlers имеют недоказанный WCET. Не заменять это WDT.
PRD FR-01 требует recovery без reboot: fallback reboot не считается выполнением.
[Контракты и инварианты](docs/FR01_P2_CONTRACTS.md),
[SDK evidence](docs/FR01_P2_SDK_STORAGE_RESTART.md).

## ADR-FR01-P4 — P3 lease и P2 drain под единым owner (2026-11-03)

Решение для экспериментальной модели: запретить независимые вызовы
P3/P2 в реальном будущем adapter и сериализовать выдачу допуска
через P4. До каждого admission проверить P3 lease deadline и
синхронно перевести P2 OPEN в DRAINING, если freshness исчезла.
После loss/hint отказать в новых операциях, не освобождать старые
tickets до подтверждённого actual resource retirement.

Альтернативы: ручной d_revoke после p3_tick (риск пропуска);
атомарный Boolean gate без владельца I/O (не закрывает гонки).
P4 host-only, без сетевого адаптера, FreeRTOS и TLS proof;
не изменяет защищённый connect_used в S3 production.
Срок подтверждения может истечь без вызова owner, поэтому
отсутствует гарантия немедленной остановки реального TCP/TLS.
Состояние FR-01 — PARTIAL; см. docs/FR01_P4_VERIFICATION.md.

## ADR-FR01-P5 — отдельная очередь и network-owner intents, не сетевой executor (2026-11-03)

Экспериментально выбрать статическую очередь FreeRTOS на 16 событий
для task-context callbacks. Производители отправляют только hints
через неблокирующую операцию, все P4/P5 mutations делает один
owner pump. Queue overflow — sticky fault, а не безусловное ONLINE.
Выходы P5 — CONNECT_INTENT и CANCEL_INTENT без сетевых эффектов.
ACK на connect за 2 секунды, иначе fail-stop; bounded backoff
1/2/4/8/16/32/60 секунд, максимум 60 секунд.

Альтернатива — непосредственные вызовы SDK из event callbacks и
изменение P4 из разных задач — отклонена: гонки/старые события и
блокировка event-loop. Сама очередь/атомарный флаг НЕ подтверждают
recovery без reboot и не обеспечивают мгновенную отмену I/O.
До реальной FreeRTOS task, SDK connect adapter, проверки TLS и HIL
FR-01 остаётся PARTIAL, production connect_used не изменяется.
См. docs/FR01_P5_TECHNICAL_SPEC.md и FR01_P5_VERIFICATION.md.

## ADR-FR01-P6 — один периодический owner и mock-retirement (2026-11-03)

В экспериментальном P6 разработана одна статическая task-функция
FreeRTOS с номинальным периодом 100мс и host fail-stop, если
последовательные наблюдения разделяют >250мс. Это не WCET proof.
Владелец использует P5 queue; все external CONNECT/CANCEL intents
в task без executor запрещены. Mock I/O ресурс не освобождается
с получением CANCEL_INTENT, а только после matching ticket и явного
флага released в unit-тесте. Real sockets не подключены.

Причина: P5 и P4 сами по себе не гарантируют периодический tick,
линейризованный отменяемый сетевой ресурс и bounded FreeRTOS latency.
Реальный reconnect, TLS/cancellation и hardware требуют отдельного
доказательства. Подробнее docs/FR01_P6_TECHNICAL_SPEC.md
и docs/FR01_P6_VERIFICATION.md.

## ADR-FR01-P6-HIL — отделённый runtime microbenchmark на реальной S3 (2026-11-03)

Разрешено и выполнено кратковременное app-only аппаратное испытание P6:
новый HIL проект намеренно не содержит Wi-Fi/HTTP/TLS/Dahua/Telegram,
в отличие от производственной прошивки. Owner task фиксирует atomic
wake/max-gap/HWM/fault; reader не наблюдает mutable owner state без
синхронизации. Реальный esp_timer+FreeRTOS xTaskDelayUntil показал
max 100ms в 12-sec idle window, stack HWM 3332 свободных bytes, 0 faults.
Оригинальный 1MiB factory восстановлен и проверен, UART app identity совпал.
Это **не** WCET proof и **не** реализация FR-01 reconnect/real I/O cancellation.
Решение: не переносить experimental owner в production до закрытия
source correlation, transport ownership, timeouts и отдельного Wi-Fi HIL;
никаких автоматических изменений NVS/eFuse и auto-delete.
[ТЗ](docs/FR01_P6_HIL_TECHNICAL_SPEC.md),
[проверки](docs/FR01_P6_HIL_VERIFICATION.md).

## ADR-S3-M1 — snapshot не обновлять до подтверждения alert delivery (2026-11-03)

В новом S3 (не C3) только после отдельного доказательства полноты
Dahua snapshot и авторизованного одобрения baseline готовить
bounded RAM-only транзакцию событий. Принятый Telegram API ответ
должен ACK-нуть каждое событие отдельно; отказ/неверный token
не меняет baseline, незаконченная транзакция запрещает overwrite.
Выбор предотвращает ложный переход baseline после failed send,
обнаруженный в логике C3, но **не решает reboot loss** без
persisted outbox. Лимит 2*64 events, RAM only, единственный owner.
Текущий parser выставляет validated_complete=0 всегда, следовательно
S3 активировать нельзя до проверенного реального API. Параметр
owner_approved сам по себе не является authentication.
C3 и физическая ESP32-S3 не менялись. См. docs/S3_ACCOUNT_MONITOR_STAGE1_VERIFICATION.md.

## ADR-S3-M2A — Telegram success != HTTP 200; fail closed (2026-11-03)

Для будущего S3 выбран один HTTPS POST `sendMessage` на операцию,
с certificate bundle+hostname, без redirect/retries, фиксированным
`api.telegram.org`, ограниченными payload/reply, строгим JSON envelope
`ok=true`, валидным message_id и matching numeric chat.id.
Только эта проверка может вызвать `s3_account_monitor_ack`.
HTTP 200 при ложном/неполном ответе сохраняет pending. Это не
гарантия прочтения пользователем и не exactly-once после timeout.
Token по контракту Bot API входит в URL path: локальный ESP-IDF
HTTP_CLIENT пишет request-line при DEBUG. Добавлен compile-time fail
для MAXIMUM_LEVEL>3 в S3 Telegram adapter (профиль 3).
Из-за отсутствия secure provisioning, полноценного Dahua snapshot
и live network owner код compile-only, не активирован в app_main.
Docs: docs/S3_M2A_TELEGRAM_VERIFICATION.md.

## ADR-S3-M2B1 — один M1 pending FIFO + bounded retry, без дублирующей очереди (2026-11-03)

M1 уже хранит до 128 pending событий; второй независимый FIFO
мог бы рассинхронизироваться с baseline. M2B-1 поэтому только
single-owner контроллер над M1: one in-flight ticket, strict
correlation, revoked != retired, post-failure exponential backoff,
8 attempts then retained pending + explicit EXHAUSTED.
Нельзя использовать retry после cancel до реального I/O retirement.
Устройство UNPROVISIONED/NOT_READY отдельно от IDLE; состояния
FAULT/STALLED/EXHAUSTED должны вести к DEGRADED, не к ONLINE.
Не использовать модельный io_retired без real transport proof.
RAM-only не решает FR-09, сброс теряет очередь; следующий этап —
secure atomic persistent outbox с отдельным fault-injection oracle.
До этого app_main, C3, устройства и настоящие сети не менялись.
Docs: docs/S3_M2B1_RAM_OUTBOX_SPEC.md и
S3_M2B1_RAM_OUTBOX_VERIFICATION.md.

## ADR-S3-N1..N7 — порядок безопасной интеграции (2026-11-03; план)

Выбрана дорожная карта: N1 authenticated provisioning,
N2 durable ACK/atomic outbox, N3 no-reboot Wi-Fi и cancel-safe
network owner, N4 Telegram smoke на **физической S3**,
N5 Dahua read-only completeness, N6 full alert pipeline,
N7 hardening/security/OTA release gates. N4 smoke не
должен зависеть от настоящих Dahua аккаунтов, но требует
готовых N1+N3; N2 обязателен для рабочих account alerts.

Это последовательность предполагаемой разработки, не
архитектурное доказательство состоявшегося HIL. Для N2
необходимо отдельно спроектировать durable ACK + baseline
commit, поскольку M1 сейчас изменяет RAM baseline при
завершении transaction. Альтернативный быстрый путь с
plaintext USB/SoftAP и токеном в прошивке отклонён.
Автоматическое удаление Dahua исключено.
Подробности docs/S3_SEVEN_STAGE_EXECUTION_PLAN.md.

## ADR-S3-UNIFIED — один исполнительный промпт, независимые приёмочные ворота (2026-11-03)

Основной вход для следующих задач — docs/S3_UNIFIED_MASTER_PROMPT.md:
в одном файле промпт + оригинальные N1–N7 roadmap и N1–N4 чек-лист.
Это устраняет необходимость вручную пересылать два документа,
но НЕ означает одновременного внедрения всех модулей или разрешения
на прошивку/eFuse/real Dahua/сохранение токена. Приоритет имеют
текущее Git-состояние, проверенные тесты, документация Espressif
и отдельный owner consent на аппаратные действия.

## ADR-S3-ALL-SEVEN — все семь этапов должны иметь одинаковые gates (2026-11-03)

Единый docs/S3_UNIFIED_MASTER_PROMPT.md обязателен для N1–N7;
B2 детализирует N1–N4, B3 — N5–N7. Ни один N5–N7 не считается
согласованным к реализации на физическом устройстве лишь из-за
наличия подробного плана. Сохраняется отдельное разрешение на
Flash/eFuse/реальный Dahua и неизменность C3.

## ADR-S3-N1A-N2A — fail-closed модели до аппаратной активации (2026-11-03)

N1A: независимая C11 policy с secret references, внешним
cryptographic verifier и secure storage callback. Bool mock
НЕ считается authentication/Flash encryption, а MODEL ACTIVE
не является разрешением N3 на открытие сети. Выбор supported
Espressif provisioning security2 исследован, но BLE/USB/SoftAP
транспорт и hardware key source ещё не подтверждены.

N2A: не менять работающий M1 и не дублировать pending FIFO,
а реализовать copy-on-write M1 checkpoint с persist-before-live
publish. При ambiguous persist blocked until trusted recovery,
а модельный saved-state не называется подтверждённым NVS.
Перед durable release нужно включить N2 через M2B ACK-owner,
добавить secure atomic journal+anti-rollback и fault/power-cut
испытания на отдельной плате.

Запрещён быстрый путь со storage в обычной NVS и токеном
в исходниках/USB без криптографической авторизации.
См. docs/S3_N1A_PROVISIONING_POLICY_SPEC.md и
S3_N2A_CHECKPOINT_TRANSACTION_SPEC.md.

## ADR-S3-AUTOPILOT — автоматизация только проверяемо безопасных действий (2026-11-03)

Создан Python 3.9 CLI runner с фиксированными host-тестами, сборкой ESP-IDF, machine-readable JSON 0600, git-preflight, lock и bounded timeouts. Поддерживает opt-in read-only inspection S3 и приватный TCP reachability probe Dahua. Не делает irreversible eFuse/Flash writes, Dahua user mutations, скрытые фоновые задания или Git push. Общее разрешение на автономную работу не заменяет идентификацию конкретной платы, проверенный backup/rollback и отдельный action gate для опасных операций. Подробности docs/S3_AUTOPILOT_SPEC.md и docs/S3_AUTOPILOT_VERIFICATION.md.

## ADR-S3-N1B0 — security evidence не равна trust root (2026-11-03)

Решение: перед любым подключением секретов добавить явный fail-closed
security-preflight с семью предпосылками. Использовать SDK status только
как частичное наблюдение, а не как достоверное подтверждение secure NVS:
сам факт CONFIG_NVS_ENCRYPTION не доказывает работающий encrypted
store, аппаратный источник ключа или успешный readback.
Host synthetic ALLOW_MODEL_ONLY никогда не означает разрешение
production network. До реальной криптографически подтверждённой
идентичности владельца/хранилища и HIL приложение S3 остаётся
offline диагностическим. Отклонён shortcut: plaintext NVS
либо активация сети по одним SDK-флагам. См.
docs/S3_N1B0_SECURITY_POSTURE_TECHNICAL_SPEC.md,
docs/S3_N1B0_SECURITY_POSTURE_VERIFICATION.md.

## ADR-S3-N1B1-N2B0 — only preprovisioned keys, no false durability (2026-11-03)

N1B1: choose ESP-IDF HMAC-based NVS Encryption using an existing
hardware-protected eFuse key and a separate guard_sec partition.
Forbidden: silently generate keys, use NVS plaintext fallback or
treat compile-time NVS_ENCRYPTION as proof of on-device secure store.
SDK adapter remains disconnected until protected key source, partitions,
physical provisioning and HIL are separately authorized and checked.

N2B0: model recovery from two authenticated alternate slots with
explicit PREPARED/COMMITTED state, authenticated slot verifier and
externally trusted generation floor; reject corruption, rollback
and ambiguous commits. This is not actual encrypted atomic Flash:
real storage, M1/M2B integration and power-cut tests are mandatory.
N3 owner model without proven network and TLS retirement cannot be
marked as PRD FR-01 DONE. N4/N5 HIL are gated separately.
See docs/S3_N1B1_N2B0_OFFLINE_VERIFICATION.md.

## ADR-S3-N2B1 — canonical codec и persist-before-ACK без ложной надёжности (2026-11-03)

Выбран ABI-independent deterministic LE wire record для M1 checkpoint
с пределом 27816 bytes, canonical names/groups и fail-closed decoder
для отдельно выделенного scratch. Данные epoch/gen сверяются с
внешними параметрами, но это не аутентификация; MAC/AEAD, NVS,
trusted anti-rollback, protected HMAC key остаются отдельным N1/N2B2 gate.

Для сохранения M2B backward compatibility добавлен опциональный
ACK callback через N2A; legacy direct M1 ACK оставлен только для
RAM-host сценариев, production путь через него ЗАПРЕЩЁН.
Результат callback=true не является достаточным — обнаруженная RED
ошибка устранена обязательной проверкой head advancement.
Memory mock persist и build не открывают сеть и не дают N2 durable.

Отказано shortcut: подмена crypto структурным validator, запись
пока открытого кодека в обычную NVS, сброс retry budget после reboot,
включение app_main без N1/N3/security/HIL.
См. docs/S3_N2B1_OFFLINE_TECHNICAL_SPEC.md и
docs/S3_N2B1_OFFLINE_VERIFICATION.md.

## ADR-S3-N1B2-N2B2-DESIGN — отделить NVS шифрование от AEAD и rollback (2026-11-03)

Зафиксированы требования для следующего этапа, но НЕ выбран окончательный
ключевой backend. N1B1 existing-only HMAC NVS path compile-only.
NVS XTS encryption не означает AEAD/anti-rollback. N2B1 codec
(до 27816 bytes) должен быть полностью аутентифицирован до публикации;
envelope связывает device/owner/epoch/gen/slot/schema/key domain.

Невозможно заявить защиту от replay старой валидной Flash без
независимого защищённого monotonic generation floor. Он остаётся
P0 неопределённостью; тратить eFuse на каждое событие запрещено.
AES-GCM и nonce policy требуют отдельного решения с доказательством
уникальности после сбоев. M2B retry ledger пока не durable.

Принята только этапность: key/floor ADR → host models+independent
oracle → SDK compile-only → отдельно разрешённый аппаратный HIL.
Документы: docs/S3_N1B2_N2B2_TECHNICAL_SPEC.md,
docs/S3_N1B2_N2B2_TEST_ORACLE.md. Firmware, hardware и credentials
не меняются из-за принятия этого плана.

## ADR-S3-N1B2-HOST-ONLY — отказ от ложного secure-store admission (2026-11-03)

До подтверждения device-bound key, независимого AEAD key domain,
owner identity и anti-rollback floor разрешена только изолированная
host-модель существующего secure-storage lifecycle. Её `MODEL_ONLY`
не может разрешить сеть, Flash/NVS операции, Dahua или Telegram.
C11-модуль и fake callbacks не заменяют SDK и HIL. Ключевой backend
и N2B2 envelope остаются OPEN/BLOCKED.
Обоснование и альтернативы: docs/S3_N1B2_N2B2_KEY_FLOOR_ADR.md.
Evidence: docs/S3_N1B2_HOST_MODEL_VERIFICATION.md.

## ADR-S3-N2B2-AESGCM-HOST — криптография без выдуманного trust anchor (2026-11-03)

Для host/prototype принят experimental wire V2: AES-256-GCM,
96-bit nonce, 128-bit tag, полные 80 B AAD, record + authenticated
marker, два слота с erase-old-marker/readback и строгим
сравнением floor==highest committed. Ciphertext — canonical N2B1.
Host OpenSSL выполняет опубликованный known-answer vector;
компилируемый S3 MbedTLS использует штатные APIs v5.5.6, но
не исполняется в app_main. Fake io/nonce/floor НИКОГДА не дают
production admission или безопасный durable ACK.

Производственные key source, nonce allocator и monotonic floor
по-прежнему OPEN/P0. Нельзя выдавать неподтверждённый MAC/crypto
за защиту Flash от отката и завершать production release.
Нельзя внедрять в сеть без owner provisioning, S3 Wi-Fi no-reboot
HIL и отдельной авторизации. Auto-delete не активировать.
Подробнее: docs/S3_N2B2_AESGCM_HOST_ADR.md,
docs/S3_N2B2_AESGCM_OFFLINE_VERIFICATION.md.

## ADR-T202-H1 — HTTPS-only interactive Mac probe вместо небезопасного HTTP (2026-11-03)

Реальный XVR остаётся без подтверждённого HTTPS/CA, версии firmware и
маршрута с Mac. Чтобы не передавать пароли по HTTP в общей сети, принято
сначала сделать только Mac diagnostic runner с обязательными
--allow-live, локальным TTY, pinned host-to-RFC1918 private IPv4,
CA/hostname TLS validation, без proxy/redirect/retry/HTTP fallback,
с использованием существующего `dahua_rpc2_read_users_once`.
Ни одного live запроса пока не проводилось. Даже SUCCESS RPC2 остаётся
UNVERIFIED completeness; ни baseline, ни auto-delete не активировать.
См. docs/T202_READONLY_AUTH_HOST_PREFLIGHT_SPEC.md,
docs/T202_READONLY_AUTH_HOST_PREFLIGHT_VERIFICATION.md.

## ADR-S3-AD1 — автономное удаление является целью, но fail-closed до реального write-admission (2026-11-04)

Владелец потребовал автоматического удаления неразрешённых пользователей
без ручного одобрения каждого события. FR-11 переопределён как P0.
В текущей S3 отсутствует проверенный Dahua delete API, RPC2 пользовательский
список всегда completeness=0, owner provisioning/долговременная запись
intent/outcome не доказаны. HTTP в неразделённой LAN не аутентифицирует
источник; от изоляции владелец отказался, поэтому сетевой P0 остаётся.

Решение: отдельно смоделировать безопасное принятие решений
(`s3_autodelete_model.[ch]`) и независимо тестировать инварианты.
Модуль НЕ связывать с Dahua transport, production_allowed=false
безусловно; никаких мутаций Dahua и C3/ESP32.
Разрешение на одно реальное тестовое удаление и включение production —
отдельные этапы с защитой admin/system, подтверждённым allowlist,
проверенным SDK/API, durable ledger и безопасным recovery.
Telegram — уведомитель, не орган подтверждения каждого удаления.
[ТЗ](docs/S3_AD1_AUTONOMOUS_DELETE_MODEL_SPEC.md);
[отчёт](docs/S3_AD1_AUTONOMOUS_DELETE_HOST_VERIFICATION.md).

## ADR-S3-TGCM1 — Telegram только для владельца, без удалённых опасных команд (2026-11-04)

Выбраны `getUpdates` без входящего порта (не webhook) и
fixed Telegram CA-verified HTTPS transport. Owner-bound commands
выполняются только по `from.id + chat.id + chat.type=private`.
Нет привязки owner ID по первому сообщению, username недостаточно.
`/pause` — запрос на durable остановку, не команда запуска;
`/arm`, `/resume`, `/delete`, `/allow` запрещены до
защищённого provisioning, Dahua API/HIL и релизных security gates.

`getUpdates(offset=N+1)` подтверждает N: нужно persist-after-effect
и verified Telegram sendMessage ACK до продвижения offset.
Host fake callbacks не дают production доказательства. Командная
обработка не подключена к диагностическому `app_main`.
[ТЗ](docs/S3_TGCM1_COMMANDS_SPEC.md);
[отчёт](docs/S3_TGCM1_COMMANDS_OFFLINE_VERIFICATION.md).

## ADR-S3-TGCM2 — fail-closed Telegram command owner + NVS secure cursor (2026-11-04)

Прежний TGCM1 был набором compile-only Telegram GET/POST и host
worker. Telegram `getUpdates(offset=N+1)` подтверждает все
обновления <=N, поэтому cursor нельзя держать только в RAM.
Выбрано: один owner-loop с проверкой immutable Wi-Fi/network epoch,
persist-after-verified-ACK, readback после commit, отказ при
повреждении/неизвестном cursor. Reconnect делает bounded retry,
а изменение поколения/невалидный ответ/ошибка NVS блокируют выдачу
команд до восстановления из защищённого источника.

NVS adapter работает лишь с существующей зашифрованной `guard_sec`
при Secure Boot v2 + Flash Encryption release + HMAC NVS Encryption;
никаких auto-provision/erase/eFuse/writes в исполняемой
диагностической прошивке. NVS commit без HIL и независимого
antirollback floor не равен доказанной долговечности.
Bot menu `setMyCommands` готово compile-only для private owner chat,
НЕ применялось к живому боту. ESP32 S3 `app_main` остаётся
диагностическим, нет реальной FreeRTOS network-owner задачи,
потому что FR-01/HIL и provisioning не готовы.

Реальное автоудаление Dahua не включалось; Telegram не авторизует
каждое автономное удаление. Следующий gate — отдельный hardware
security/provisioning + HIL без опасных изменений.
[ТЗ](docs/S3_TGCM2_OWNER_CURSOR_SPEC.md);
[проверки](docs/S3_TGCM2_OWNER_CURSOR_OFFLINE_VERIFICATION.md).

## ADR-S3-TGCM3 — staged Telegram owner bootstrap без запуска Flash/eFuse (2026-11-04)

Прежний TGCM2 требовал уже проверенную защищённую NVS-запись
owner-bound Telegram cursor, но не создавал её безопасным способом.
Выбрана one-shot модель: **подтверждённые извне** owner-auth/physical
maintenance → encrypted credentials write/readback →
однократная запись initial cursor/readback. Любая ошибка, mismatch
или missing protected credentials → fail-closed и erase staging.
Existing owner/cursor не перезаписываются через bootstrap.
Две NVS записи не образуют atomic transaction: при сбое
необходима отдельно авторизованная recovery path.

Host flags не равны криптографическому proof, NVS success не равен
независимому trusted anti-rollback; production admission=false.
Реальный S3 app_main, partition layout, firmware, keys, NVS/eFuse,
Dahua, Telegram не изменены. USB осмотрен только по метаданным.
Включение security функций на реальном образце и прошивка требуют
отдельного разрешения, предварительного rollback plan и HIL.

[ТЗ](docs/S3_TGCM3_PROVISIONING_PRECHECK_SPEC.md),
[отчёт](docs/S3_TGCM3_PROVISIONING_PRECHECK_VERIFICATION.md).

## ADR-S3-TGCM4 — доказательство владельца отдельно от безопасной загрузки

2026-11-04. One-shot domain-separated HMAC-SHA256 session связывает device,
nonce, owner/private chat, generation и canonical configuration hash.
Уникальный enrollment HMAC_UP key не используется для NVS; physical/entropy
admission внешние и пока не реализованы. Proof не заменяет Telegram TLS
sender identity. Production admission не выдаётся.

Secure init ESP-IDF может вернуть OK для уже открытой plaintext NVS:
require revoke/deinit/secure-init/cleanup и private prepared marker.
Одни flags/partition больше недостаточны. Single-owner lifecycle обязателен.
Pause — отдельная bound stopped-only запись, идемпотентна, без resume.
Owner+cursor+pause проверяются полностью до выдачи token; partial/mismatch
не ремонтируются автоматически. Сохраняем старые TGCM schemas вместо
непроверенной миграции. XTS не AEAD; независимый rollback floor и настоящий
stop/drain остаются BLOCKED. app_main не активировать.
[ТЗ](docs/S3_TGCM4_OWNER_RECOVERY_SPEC.md),
[review](docs/S3_TGCM4_SECURITY_REVIEW.md).

## ADR-S3-TGCM5 — структурная проверка не является допуском (2026-11-05)

Выбраны неисполняемый JSON production intent, кандидат CSV и
stdlib-only офлайн-валидатор. Он отклоняет разрешения release/записи
и всегда выдаёт RELEASE_BLOCKED: без аппаратной проверки eFuse,
HMAC NVS, независимого anti-rollback floor, recovery/OTA и HIL
никакой security admission невозможен.

XTS-AES-128 + два независимых HMAC + три SB digest теоретически
занимают 6/6 блоков. XTS256 требует 7/6 — этот план отклоняется.
Реальные BLOCK_KEY не назначены; разрешений на burn/flash/reset нет.
Альтернатива включить production ESP-IDF security Kconfig прямо
в диагностической прошивке отклонена из-за риска автоматических
необратимых действий при будущей загрузке. SECURE_VERSION —
anti-rollback прошивки, не Telegram owner/cursor/pause.
См. docs/S3_TGCM5_PRODUCTION_PROFILE_SPEC.md
и docs/S3_TGCM5_KEY_OTA_ARCHITECTURE.md.

## ADR-S3-TGCM6 — нельзя вывести свежесть состояния из eFuse/NVS модели (2026-11-05)

Разрешены только статический factory template и host recovery oracle.
Нет BLOCK_KEY assignment, аттестации, утверждения оператора или команды burn.
HMAC/NVS XTS не исключают полный replay корректного Flash-снимка;
SECURE_VERSION относится к firmware, не к состоянию Telegram.
Внешний secure element потенциально сохраняет автономность, но
компонент/протокол/BOM не выбраны. Удалённая квитанция изменяет
архитектуру без сервера и offline semantics. ADR остаётся OPEN.
Требуются provenance, authenticated binding, power-cut/HIL и отдельные
разрешения. [Полный ADR](docs/S3_TGCM6_FLOOR_RECOVERY_ADR.md).

## ADR-S3-TGCM9 — power-cut модель не является разрешением (2026-11-05)

Использовать TGCM9 исключительно для верификации fail-closed инвариантов
синтетической state machine. При mismatch/pending/corruption/отсутствии
внешнего floor состояние STOPPED; запрет реального Telegram ACK и Dahua delete
не реализован, а лишь выражен в oracle. Совпадение старых (snapshot, floor)
остаётся обнаруженной уязвимостью модели без независимого hardware trust anchor.
Первоначально обнаруженные invalid committed generation и orphan pending_durable
исправлены и покрыты тестами. Production BLOCKED.
[Проверки](docs/S3_TGCM9_MAC_VERIFICATION_20261105.md).

## ADR-S3-TGCM10 — MAC binding не заменяет trusted floor (2026-11-05)

Допущен только mock receipt HMAC-SHA256 для проверки canonical
context binding в host тестах. Ключи fixtures синтетические, нет
внешнего issuer/доказанного independent monotonic counter.
Даже когда receipt соответствует digest, nonce, identity и floor,
всё равно STOPPED/NO_POLL/NO_DELETE/NO_ACK/RELEASE_BLOCKED.
Контракт не интегрируется в firmware. Microchip TNGTLS counter
не связан с ключами; I2C read не доказывает подлинность floor.
Не внедрять production без factory protocol, independent hardware
provenance и HIL. [Отчёт](docs/S3_TGCM10_VERIFICATION_20261105.md).

## ADR-NP01 — isolated owner ledger, no runtime transport wiring (2026-11-05)

Исходный commit/ветка NP-01.1 не найдены. Вместо изменения рабочей
прошивки создана независимая лабораторная ветка от доступного clean
`6264e6e`. Реализован bounded single-owner C ledger, отделённый от
FR-01/P5/P6, ESP-IDF, реальных сокетов и network callbacks.
Wi-Fi loss запрещает новые операции, epoch не переоткрывается до
подтверждения освобождения всех ресурсов; при cleanup ambiguity/timeout
действует sticky quarantine. Повторный `tp_init` блокируется.
Верификация хоста не является доказательством TCP/TLS cleanup.
Нельзя подключать в app_main или включать auto-delete до реального SDK
executor + cancellation evidence, serialized ordering и HIL.
[Основание/проверки](docs/NP01_HOST_VERIFICATION_20261105.md).

## ADR-NP02 — synthetic stage witnesses, not transport release (2026-11-05)

Выделен host-only `np02_gate` поверх NP-01. Только завершение
последовательных IO_RETURN, CLOSE_OK, CLEANUP_OK, WORKER_EXITED и
CALLBACKS_QUIESCED допускает `tp_finish(...,retired=true)` в модели.
Отдельный `np02_global_fault()` блокирует модель, если потерян весь
callback/ticket (например, будущий queue overflow).

SDK ESP-IDF v5.5.6: `esp_http_client_cleanup` внутри вызывает close,
но игнорирует код close и возвращает ESP_OK для ненулевого handle;
`esp_http_client_cancel_request` заново открывает socket. Поэтому
успех cleanup/cancel не равен доказанной остановке TCP/TLS.
Реальный executor, callbacks/worker lifetime, события Wi-Fi и durable
epoch остаются отдельными непроверенными условиями. Рабочие HTTPS
адаптеры, `app_main` и устройства не затрагивались. Production BLOCKED.
[Анализ](docs/NP02_HOST_VERIFICATION_20261105.md).

## ADR-NP03 — one-shot HTTP handle, SDK compile-only, no forced cancel (2026-11-05)

Для изолированной лабораторной проверки принят однопроходный
`init→perform→classify→close→cleanup` вместо попыток вызывать
`esp_http_client_cancel_request` из другой task: последний SDK API
может открыть новый socket и не доказывает окончание предыдущего
оператора. NP-03 проверяет код close отдельно от cleanup, в т.ч.
при cleanup==ESP_OK. Повторный вызов и синхронный reentry блокируются;
на ошибки следует sticky QUARANTINED, без retry внешних операций.

`sdk_http_port` получает ESP-IDF v5.5.6 типы и собирается отдельно,
но классифицирует любой ответ как AMBIGUOUS, пока не появился
проверенный application-level verifier. Host mock PASS не доказывает
реальный task join/callback quiescence. Никакого подключения к
`app_main` или работающим Dahua/Telegram, production BLOCKED.
[Отчёт](docs/NP03_SDK_LIFETIME_HOST_VERIFICATION_20261105.md).


## ADR-NP04 — bounded SPSC with out-of-band sticky fail-stop signals (2026-11-05)

Принята изолированная модель с одним producer и сериализованным
consumer/owner (НЕ MPSC/ISR). Очередь на 8 событий применяет C11
atomic release/acquire, а overflow/fault/Wi-Fi loss фиксирует
вне очереди через атомарные sticky bits. Переполнение запрещает
продолжение и переводит NP-02 в QUARANTINED; нельзя молча терять
свидетельство освобождения handle.

JOINED/QUIESCED события НЕ считаются доказательствами: они вызывают
только host mock witness (VERIFIED/PENDING/FAILED). Строгая NP-03
последовательность сохраняется, без прямого сетевого вызова.
Контрольные отрицательные мутации обнаруживаются тестами.
Атомарность относительно реального Wi-Fi потери, blocking I/O,
межзадачная MPSC, настоящие FreeRTOS join/callback quiescence
и durable recovery остаются неподтверждёнными. Production BLOCKED.
[Спецификация](experiments/np04/SPEC.md),
[отчёт](docs/NP04_SPSC_OWNER_QUEUE_HOST_VERIFICATION_20261105.md).


## ADR-NP05 — MPSC static FreeRTOS queue before single-producer NP-04 (2026-11-05)

NP-04 — SPSC, не допускает параллельных producer. Для будущей
многозадачной архитектуры выделена отдельная bounded MPSC mailbox,
получающая копии `np04_event` от task-producers. Ровно один owner
вызывает `np04_post`, сохраняя исходный SPSC контракт. SDK adapter
использует проверенные в ESP-IDF v5.5.6 `xQueueCreateStatic`,
`xQueueSendToBack(...,0)` и `xQueueReceive(...,0)`; ошибка
постановки или потеря события отмечает sticky quarantine.

SDK-port НЕ создаёт FreeRTOS worker, и статус `JOINED` в host тестах
— только mock assertion. Не подменять передачу события доказательством
снятия HTTP/TLS callback/worker lifetime; реальная task termination
и platform deadline остаются отдельными release blockers. HTTP
на Dahua и production остаются заблокированными.
[Отчёт](docs/NP05_FREERTOS_MPSC_MAILBOX_VERIFICATION_20261105.md).


## ADR-NP06 — persistent worker PARKED не равен WORKER_EXITED (2026-11-05)

Реальный SDK ESP-IDF 5.5.6 предоставляет статическое создание FreeRTOS
задачи и `vTaskDelete`, но API уведомления и самоуничтожение
не являются доказанным `join` для освобождённого HTTP/TLS handle.
В лабораторном NP-06 применяется долгоживущий статический worker,
который после одноразовой работы докладывает состояние PARKED.
Это **не** позволяет автоматически испускать NP-03 `WORKER_EXITED`.

Для callbacks принят атомарный `STOP | active_refs` с CAS.
Положительный переход в модельный RELEASE_CANDIDATE требует нуля
активных callbacks и двух независимых platform witnesses.
В SDK-порту оба свидетеля намеренно возвращают PENDING,
потому что реальная регистрация/отмена callback и task join
не реализованы. Дедлайн только опрашиваемый, не принудительный
`vTaskDelete`; при ошибке остаётся QUARANTINED.

Host mock PASS и ESP-IDF compile/link PASS не разрешают
реальное Wi-Fi/TLS resume, Dahua HTTP или удаление пользователей.
Production BLOCKED.
[Анализ](docs/NP06_WORKER_LIFETIME_HOST_VERIFICATION_20261105.md).


## ADR-NP07 — запрет считать SDK cleanup / unregister доказательством quiescence (2026-11-05)

После чтения установленного ESP-IDF 5.5.6 подтверждено:
`esp_http_client_cleanup` внутри повторно закрывает HTTP
connection и игнорирует результат этого close; отдельно успешно
выполненный cleanup не доказывает результат явного close.
`esp_event_handler_instance_unregister` отменяет регистрацию
обработчика в default event loop, но реальная гарантия отсутствия
уже исполняющихся callbacks этим опытом не проверена.

Поэтому NP-07 фиксирует только индивидуальные свидетельства
операционного уровня (HTTP effect, explicit close, cleanup,
NP-03 result) и отдельно требует unregister+callback drain,
STOP и отсутствие NP-06 активных ссылок. Положительный
результат в host тестах зависит от явного синтетического
host witness. Реальный SDK-порт barrier ВСЕГДА PENDING.
NP-07 никогда автоматически не переводит NP-03
`WORKER_EXITED` и не открывает network transport.
Режим production остаётся BLOCKED до платформенного
доказательства/интеграционного HIL.
[Отчёт](docs/NP07_RESOURCE_RELEASE_PROOF_VERIFICATION_20261105.md).


## ADR-NP08 — изолированный no-task custom event loop вместо недоказанного join (2026-11-05)

В ESP-IDF v5.5.6 подтверждено: `esp_event_loop_create` с
`task_name=NULL` не создаёт dedicated task, а callbacks исполняются
при явном `esp_event_loop_run`. Это позволяет в контролируемой
топологии назначить одного owner для dispatch, unregister и удаления
**отдельного** custom event loop. Default event loop и HTTP SDK
пока не подменяются этим лабораторным решением.

Для producer установлен атомарный STOP + активный счётчик lease.
Уничтожение loop разрешает модель только после прекращения новых
отправок, освобождения всех lease, завершения dispatch, состояния
NP-06 PARKED, STOP и нуля активных callback refs. SDK errors
переводят объект в quarantine без повторного использования.
SDK send failure должен устанавливаться ДО освобождения
последней producer-аренды, иначе возможна гонка с unregister/delete;
исправлено и покрыто R44. SDK `post==ESP_OK` не гарантирует delivery.

Реальный на ESP32 event-loop runtime, чужие callbacks, FreeRTOS
worker exit, http_client/TLS и HIL не проверялись. NP-08
не устанавливает `NP07_CALLBACKS_DRAINED` и не разрешает
`NP03_WORKER_EXITED`. SDK runtime witness остаётся PENDING.
Production BLOCKED.
[Отчёт](docs/NP08_PRIVATE_LOOP_QUIESCENCE_VERIFICATION_20261105.md).


## ADR-NP09 — compile-only кандидат HIL и независимый логовый oracle (2026-11-06)

NP-08 — host-model с настоящими SDK заголовками, а не работающий
на ESP32 тест. Нельзя принимать `RETIRED` или serial `PASS`
за доказательство физического освобождения callback context.
В NP09 выделена собственная ESP-IDF цель с default
`CONFIG_NP09_HIL_AUTORUN=n`: она не запускает даже
синтетический тест через `app_main`, пока не принято отдельное
hardware approval решение. Отдельная сборка autorun=y проверена
**только** на компиляторе и линкере, физически не запускалась.

Вывод лога проверяет строгий fail-closed Python oracle;
при успешном форматном результате выводится только
`TRANSCRIPT_SCHEMA_OK (NOT_HIL_VERIFIED)`.
Текст не является свидетельством устройства; настоящий
HIL требует operator attestation, SHA-256 собранного образа,
read-only board info, результатов serial capture,
повторов и аппаратных fault-injection. H04–H11 не реализованы
в candidate и не считаются пройденными.
Никакой auto-enable сетевого транспорта, Dahua delete,
Flash/eFuse/OTA в NP-09 нет.
[План](docs/NP09_HIL_TEST_PLAN_20261106.md),
[отчёт](docs/NP09_HIL_PREFLIGHT_VERIFICATION_20261106.md).

## ADR-NP09-H03 — bounded task notification вместо непроверенного join (2026-11-07)

Для проверки запрета поздней отправки через NP08 wrapper применена
одна статическая FreeRTOS producer task с уведомлениями READY,
release after STOP, ACK, release after RETIRE, ACK.
До подтверждения каждой ACK владелец не выполняет следующий
teardown; при timeout оставляет boot-lifetime контекст и FAIL.
После успешного теста task остаётся пассивной со статическим стеком
до reboot: это намеренно **не task join** и не production cleanup.

Отдельный `CONFIG_NP09_H03_AUTORUN=n` по умолчанию
исключает случайный запуск. Host pthread mock и 16MB
ESP-IDF HIL проверены на физической S3 с обязательным
factory app rollback. H03 успех не разрешает
автоматическое сетевое admission, TLS close, Wi-Fi recovery
или изменение аккаунтов Dahua. [Проверка](docs/NP09_H03_LATE_PRODUCER_VERIFICATION_20261107.md).

## ADR-NP09/H04 — bounded wait and event-run-zero dispatch semantics (2026-11-07)

Используем существующий ESP-IDF v5.5.6 `esp_event` и NP08
producer lease. H04 требует конкурентных synthetic posts
четырёх pinned FreeRTOS tasks. Прежнее ожидание mutex с
0 ticks вызвало аппаратные FAIL; отдельный bounded post API
0..10 ticks не изменяет старый strictly nonblocking API.
Каждый вызов SDK `esp_event_loop_run(...,0)`
в установленной версии исполняет максимум одно событие;
поэтому владелец после ACK четырёх producers вызывает
dispatch четыре раза с проверкой increments +1.

Контракты проверены host и в одном физическом bounded H04
(32 callbacks, четыре post запрещены после STOP), но не
обеспечивают hard real-time, произвольную quiescence,
TLS release или FreeRTOS worker join. Три прежних
аппаратных FAIL сохранены как исторические доказательства.
[Отчёт H04](docs/NP09_H04_DEVICE_VERIFICATION_20261107.md).

## ADR-NP09/H05 — повторное чтение FAILED после zero leases (2026-11-07)

В NP08 до H05 существовала TOCTOU-гонка:
owner мог прочитать STOPPED до того, как producer
опубликовал SDK FAILED и освободил последнюю lease.
Последующий `lease_count=0` сам по себе не
означал, что ранее прочитанный `phase` всё ещё
действителен. Тестовая точка переключения потоков
детерминированно воспроизвела незаконный SDK unregister.

Минимальное исправление: после acquire-наблюдения
нулевой lease count вновь прочитать `phase` с acquire
и при FAILED вернуть QUARANTINED **до**
`esp_event_handler_instance_unregister_with`.
Соблюдать последовательность
`phase FAILED release` → `lease decrement seq_cst` →
`owner lease count seq_cst` → `owner phase acquire`.
STOP запрещает новые leases; нет fallback/retry
после SDK error.

Отдельный fake host тест (11 schedules, 2 mutants)
и регрессия PASS. Реальный SDK-entered HIL **NOT RUN**;
этот фикс не разрешает TCP/TLS release и не
является task join.
[Oracle](docs/NP09_H05_PHASE_LEASE_RACE_ORACLE_20261107.md),
[доказательства](docs/NP09_H05_HELD_SDK_VERIFICATION_20261107.md).

## ADR-NP09-H05 — ESP-IDF component override для SDK witness
Статус: принято. Аппаратный результат — BOUNDED HIL PASS (один прогон,
только success-путь); см. ADR-NP09-H05-AUDIT. Исправлено 2026-11-08
после независимого аудита (первая редакция содержала неточности).
Контекст: H05 требует подтвердить, что producer находится внутри
реального `esp_event_post_to`, а не в обёртке перед ним, когда владелец
выполняет STOP.
Решение: локальная копия компонента `esp_event` в
`experiments/np09/idf/components/esp_event/`. От SDK v5.5.6 отличается
одним блоком (7 добавленных строк) после `posts_in_flight++` и
`portEXIT_CRITICAL` (вставка после строки 972 SDK-файла), под
`#if CONFIG_NP09_H05_SDK_WITNESS`. Хук `np09_h05_sdk_entered_hook()`
из `h05_probe.c`, пока включён «gate», выставляет атомарный флаг и
**блокируется на** двоичном семафоре (до 2000 мс); семафор отпускает
владелец после проверок STOP/teardown.
Проверено независимо (аудит): `diff -ru` с установленным SDK даёт ровно
этот блок; в лабораторном ELF `call8` на хук находится по адресу
`0x42013d58` внутри `esp_event_post_to` (`0x42013ce8`); в default-сборке
символов H05 и вызова хука нет.
Не оценивалось: другие способы (отладчик, перехват символов) —
рассматривались только как неподходящие для автоматизированного прогона,
замеров не было.
Ограничения: влияние на тайминг НЕ измерялось; при включённом witness хук
удерживает вызывающую задачу до 2 с, то есть меняет тайминг SDK-вызова.
Хук стоит ДО `xSemaphoreTakeRecursive(loop->mutex)` и `xQueueSendToBack`,
поэтому состояние «внутри очереди» не проверяется. Хук не проверяет, какая
задача и какой цикл вызвали SDK; в образе ровно два вызывающих
`esp_event_post_to`: `np08_sdk_post_bounded` и внутренний
`find_and_unregister_handler` SDK.
Следствие: при смене версии ESP-IDF копию `esp_event.c` нужно сверить с
новой версией. Файл `sdkconfig.rename` компонента исключён `.gitignore`
(`sdkconfig.*`), поэтому в Git его нет (см. отчёт аудита о сборке из
чистого архива).

## ADR-NP09-H05-AUDIT — декомпозиция статуса H05 и строгая приёмка журнала
Статус: принято 2026-11-08 (ветка `lab/np09-h05-independent-audit-20261108`).
Контекст: `STATUS.md` объявлял «H05 HIL PASS», `TASKS.md` содержал и
«NP09-H05 DONE», и «H05-HIL NOT RUN»; валидатор принимал журналы с
`teardown_final status=99` и перестановкой `lease_held`/`stop`; поля
`END` (`sdk_entered`, `leases_at_stop`, `teardown_wait`) печатаются
зондом литералами.
Решение:
1. Единый статус H05 не используется; ведётся таблица по измерениям
   (build, host, физический запуск, success-путь, error-путь, timeout,
   restore приложения, restore загрузчика и разметки, production) со
   значениями PASS / FAIL / NOT RUN / NOT VERIFIED / INCONCLUSIVE /
   BLOCKED и допустимым BOUNDED HIL PASS.
2. Валидатор `validate_h05.py` проверяет точную грамматику и
   согласованность полей, но всегда сообщает `provenance=NOT_ESTABLISHED`.
   Корпус из 234 случаев, мутации самого валидатора, контрольный прогон на
   замороженной копии прежнего валидатора.
3. Исходники зонда и override НЕ менялись, чтобы прошитый бинарник
   оставался привязан к закоммиченным исходникам (секции пересобранного
   ELF побайтно совпали с прошитым).
Альтернатива: усилить зонд сразу (проверка задачи в хуке, независимые
счётчики SDK unregister/delete). Отложено: изменит бинарник и потребует
нового разрешённого HIL, иначе итоговое утверждение опиралось бы на
непроверенный образ.
Последствия: W07 (SDK unregister/delete 0/0 при удерживаемом lease),
W12 (error-путь) и W14 (timeout хука) на железе НЕ проверены; восстановление
загрузчика и разметки подтверждено чтением Flash 0x0..0xFFFFF (readback 2026-11-08, совпадение с бэкапом). Production BLOCKED.

## ADR-T202-P — первый контакт с Dahua без учётных данных; HTTP-режим не добавлен (2026-11-08)

Решение: первый сетевой шаг к регистратору — `--tls-check` (TCP + TLS
handshake по явно заданному CA и имени, `CURLOPT_CONNECT_ONLY`, без HTTP-запроса
и без ввода credentials). Только после `T202_TLS_CHECK_OK` и появления
отдельной учётной записи минимальных прав — один `--allow-live` (4 RPC).
Мотивировка: ответить на вопросы «есть ли HTTPS» и «проверяем ли сертификат»,
ничего не раскрывая; неверный пароль и блокировка исключены на этом шаге.
CLI сообщает грубые классы отказа и числовой `error.code` Dahua (без текста
ответа), исход logout всегда наблюдаем.
Альтернативы: (1) HTTP-режим для XVR5104C-S2 — отклонено без отдельного ADR и
изолированного стенда (MITM, офлайн-подбор по H2); (2) сразу `--allow-live` —
отклонено: смешивает диагностику TLS с риском для учётных данных.
Ограничения: смысл кодов Dahua не подтверждён; полнота списка недоказуема
(`validated_complete=0`); mock-тесты не доказывают поведение реальной firmware.
Сопутствующие исправления: граница вложенности JSON 16 до cJSON (стек ESP32),
затирание дерева cJSON в парсере списка. См.
docs/T202_DAHUA_REAL_READONLY_PREFLIGHT.md.
