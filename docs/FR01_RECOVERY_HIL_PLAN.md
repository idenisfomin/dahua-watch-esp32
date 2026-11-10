# FR-01 — план подготовки и будущих HIL, NOT RUN

2026-11-02. План не разрешает подключение/сброс/прошивку рабочей ESP32-S3.
T201H подтверждает восстановление factory, но boot не доказывает текущий monitoring.
Использовать отдельную тестовую S3 N16R8 и изолированную AP без пути к Dahua/LAN.

## До аппаратного разрешения

1. Выбрать A/B/C после закрытия proof obligations FR01_RECOVERY_ARCHITECTURE.md.
   Текущий compile-only target не умеет recovery; прошивать его для проверки
   reconnect бессмысленно. Сначала нужен отдельный adapter и новая code review.
2. Для C определить backend бюджета: atomic reservation, integrity/version,
   rollback/power-loss policy, максимум6, отсутствие automatic refill на GOT/boot.
   Смоделировать torn writes/old-valid record, не только bad CRC.
3. Отдельно согласовать credentials continuity. Текущий RAM-only JOIN не переживает
   reboot; записывать рабочие credentials или вшивать пароль запрещено. Выделенный
   механизм с synthetic credentials должен пройти security review до HIL.
4. Подготовить owner transport cancel/drain с понятным deadline, один free/close,
   discard поздних completion; служебные validation probes отдельно от RPC2/Telegram.
5. Подготовить bounded telemetry free/min/largest heap, обе stack watermarks,
   WDT/reset reason, budget/phase/call result/callback observation sequence.
   Не логировать SSID/password/IP/MAC/raw payload. Потери telemetry считать явно.
6. Instrumentation только отдельной SDK копии: provenance до enqueue, loss/late
   posts, timers, default handlers, shutdown path. Не подменять source epoch
   текущим значением при доставке. Результаты public SDK и patched SDK разделять.

## Preflight отдельной платы (только после нового разрешения)

- Установить ревизию, flash/PSRAM, интерфейс и конкретный serial port. Старый порт
  рабочей S3 не переносить автоматически. Открытие UART может сбросить устройство.
- Уточнить текущие security state и Flash/partition layout; старые сведения T201H
  не являются live паспортом новой платы. Никаких изменений eFuse/security.
- Если на плате полезный образ: согласовать backup, hash/размер, независимое чтение
  и проверенный restore-путь. Нет rollback/стабильного питания — STOP.
- Стабильное отдельное питание, исправный кабель; AP с отключёнными upstream links,
  известный DHCP lease pool, отдельный terminal без echo/history.
- Логи/backup вне Git, каталог0700/файлы0600. Никакого Dahua клиента или Telegram.

## Последовательность будущей проверки

| Шаг | Воздействие | Требуемое наблюдение / STOP |
|---|---|---|
|1|Boot без AP|Один connect permit после durable reserve/backoff; gate closed; no-AP timeout |
|2|Неверный synthetic password|Reason если доступен; terminal auth policy, без reboot storm |
|3|AP с DHCP|CONNECTED/IP observation, отдельно доказанный validation; probe/Dahua readiness не смешивать |
|4|AP off во время CONNECTING|Gate revoked, late GOT не открывает; bounded drain/recovery |
|5|AP off после validated|Новые I/O запрещены, старые owner sessions завершены/закрыты |
|6|AP on через1/10/60/300s|Новый реальный сеанс только при оставшемся budget; measured downtime |
|7|Same/new lease|Адрес не source identity; invalid old sessions не используются |
|8|Held old GOT после ACK/connect|Reject с доказанным происхождением либо SAFE_OFFLINE; false validated STOP |
|9|Поздние LOST/дубликаты/dispatcher delay|Нет double cleanup, false ONLINE, unbounded queues |
|10|Post OOM/overflow, connect/stop failures|Sticky safe state; unknown SDK state не скрыт повторным init |
|11|Нет DHCP / pending validation|Deadline исполняется, поздний GOT не отменяет timeout |
|12|Crash до/после reserve и перед connect|Не больше6 permits; slot loss допустим, extra permit недопустим |
|13|Reset во время recovery, brownout/power loss|Ledger/reset policy выполняется; missing/corrupt ledger safe offline |
|14|Длительный outage и AP после budget exhausted|Нет новых автоматических resets; явно safe offline, НЕ recovery PASS |
|15|Длительные циклы с отдельно доверенным refill|Не меньше1000 recovery cycles, проверка heap/stack/WDT и resource trend |

Для C отдельно измерить shutdown-handler latency: таймер/WDT нельзя считать
работающим, если он запускается только после потенциально зависшего shutdown.
После фактического reset старые software tasks/queues не должны исполняться;
сетевой DHCP replay проверяется отдельно и не считается event-queue replay.

## Приёмка и остановка

Safety и liveness оцениваются отдельно. Нужен новый реально работающий сеанс,
допуск только после validation и успешная отдельная тестовая операция. Постоянно
закрытый gate/запрет повторного connect не является успешным восстановлением.
Отсутствие опасного порядка в1000 циклах не заменяет source/reset доказательство.

STOP при рабочей сети/любом обращении к Dahua, утечке данных, false validated,
неожиданном reset storm, WDT/panic, monotonic heap loss, budget rollback,
непредусмотренной Flash записи, потере логов или невозможности восстановления.
Сохранить несекретную трассу, отключить тестовый сценарий; восстановить только
согласованным образом/layout/security procedure и проверить boot владельцем.
Никаких новых аппаратных действий в текущем этапе не выполнено.
