# S3-AD1 — автономное удаление: host-only policy model, ТЗ до кода

Дата: 2026-11-04. Статус: **проектирование и проверка только на фикстурах**, без вызовов Dahua.

## Цель

После защищённой однократной настройки устройства разрешённые пользователи задаются владельцем, а **неразрешённые** должны обнаруживаться и (после доказанных защитных условий) удаляться автономно, без подтверждений Telegram на каждый случай. Автономность не означает разрешение разрушительных действий при недостоверных данных.

## Исходная действительность

- Фактические \`dahua_rpc2_client.c\` и \`dahua_snapshot.c\` делают только read-only: \`userManager.getUserInfoAll\`, всегда возвращают \`validated_complete=0\`. Никакое изменение в S3 \`app_main\` не подключает Dahua или удаление.
- \`s3_account_monitor.c\` отвечает за Telegram-алерты с ACK, не за allowlist/удаление. Его не изменять.
- Современный публичный Dahua HTTP API специфицирует CGI \`userManager.cgi?action=deleteUser\`; сторонние проекты описывают RPC2 \`userManager.deleteUser\`. **В конкретной DHI-XVR5104C-S2 3.218.0000002.5 протокол, права, reserved flags, поддержка и исход операции НЕ проверены.** Никаких запросов на изменение не посылать.
- Пользователь не желает VLAN/изоляцию и отказ от внешнего доступа; HTTP при этих условиях допускает подмену сеанса и ответов и **не удовлетворяет требованию аутентичности**. Даже идеальная локальная policy не делает HTTP безопасным.

## Модель: хостовый симулятор решения, а не разрешение на реальные операции

\`s3_autodelete_model.[ch]\` выполняет детерминированный анализ **только в памяти**. В модуле не должно быть транспорта, сетевого API, записи Flash, отправки RPC, удаления или публичного разрешения на production. \`s3_autodelete_production_admitted()\` неизменно возвращает false. Тестовый флаг \`owner_approved\` не является доказательством аутентифицированного provisioning.

Состояния: DISARMED → OBSERVING → STAGED → READY_FOR_SIMULATION → AWAITING_REOBSERVATION → OBSERVING, либо SUSPENDED из любого состояния при ошибке/неоднозначности. После reboot модель снова DISARMED. Никакого автоматического повтора при неоднозначном исходе запроса.

- Конфигурация: разрешённый owner-provisioned allowlist с явно защищённым \`admin\` и сервисной учётной записью, без дублирующихся/некорректных имён; лимит **не более двух** тестовых намерений за эпоху модели. Настройка должна быть получена через отдельный защищённый workflow, который ещё не создан. Нельзя автоматически одобрять первый снимок.
- Входные snapshots: \`validated_complete == 1\`, 1..64 пользователей, уникальные имена без различий в регистре, валидные bounded group/name; каждый снапшот содержит учётную запись \`admin\`. Этот флаг из внешнего реального источника сейчас не достижим: live разрешение BLOCKED.
- Неизвестные аккаунты: в один момент можно анализировать **только один**; если два и более — SUSPENDED, без массового удаления. Защитить admin, root, system, default, 888888, 666666 и все owner-allowlisted имена. Для кандидата группа должна быть точно \`user\` (регистр неважен); иные/отсутствующие группы — SUSPENDED. Эти имена НЕ гарантируют полный список системных учётных записей конкретной firmware.
- В каждом снимке должны присутствовать все заранее разрешённые аккаунты с неизменными группами. Их исчезновение/изменение ⇒ SUSPENDED, не попытка удаления.
- Для устойчивости требуется два **разных, последовательных по владельцу снимка**, оба полных и с неизменным набором пользователей/групп (порядок строк может отличаться). Первая встреча STAGED; только вторая — READY_FOR_SIMULATION. Каждое наблюдение имеет strictly increasing, externally-authenticated epoch-local sequence ID. Контроль ID внутри модели — тест инварианта, но не доказательство подлинности его источника.
- Единственный интерфейс выдачи операции называется \`claim_simulated_intent\`: в тесте возвращает имя и token, увеличивает лимит, переводит в AWAITING_REOBSERVATION. **Не вызывает API Dahua**. Повторный вызов не возвращает действие. После моделируемой операции новый полный snapshot с исчезновением кандидата устанавливает CONFIRMED_ABSENT (не доказательство, что его удалил именно наш клиент); если остался — SUSPENDED и **никаких повторов**.
- Любой сетевой таймаут, error, невалидный/неполный snapshot, rollback ID, изменение конфигурации, другая учётная запись, несоответствие group, превышение лимита или неоднозначный результат ⇒ SUSPENDED; далее только re-provision/model reset. Не обновлять trusted baseline; отправка Telegram не даёт прав на удаление.
- Запрещено автоматически исполнять sim intent через реальный Dahua transport. Для будущего production нужна **независимая** проверка полноты/свежести/подлинности снимков и списка защищённых пользователей, verified delete API на конкретном firmware, durable write-ahead ledger, fail-safe recovery после питания, quota across reboot, least privilege, отдельное owner enable и HIL. Если у пользователя HTTP без изоляции, MITM риск остаётся P0.

## Oracle до реализации

| ID | Сценарий | Результат |
| --- | --- | --- |
| AD01 | без подтверждённого allowlist/armed | DISARMED, no action |
| AD02 | allowlist без admin, имена пустые, duplicate | reject configuration |
| AD03 | первый полный снимок с одним неизвестным user | STAGED, no action |
| AD04 | второй идентичный полный снимок, новый seq | READY_FOR_SIMULATION |
| AD05 | повторный claim | выдать token один раз |
| AD06 | отсутствует кандидат на следующем полном снимке | CONFIRMED_ABSENT (not verified delete), then idle |
| AD07 | пользователь остался / ambiguous outcome | SUSPENDED, no retry |
| AD08 | incomplete, malformed, duplicate, missing admin | SUSPENDED, no action |
| AD09 | неизвестные admin/group, защищённые имена, 2 unknown | SUSPENDED, no mass delete |
| AD10 | старый или повторяющийся sequence | SUSPENDED, no action |
| AD11 | список/группа меняется между снимками | require restaging or suspend, no action |
| AD12 | порядок пользователей поменялся | одинаковые snapshots по смыслу |
| AD13 | больше разрешённого числа simulated intents | SUSPENDED, no action |
| AD14 | init after reset | DISARMED, pending lost by design; durable production blocked |
| AD15 | production gate | always false |
| AD16 | HTTP/RPC2/snapshot fixture is unverified | no action |

## Критерии этапа

Отдельный branch, docs-first commit, host ASan/UBSan, Clang Analyzer, offline autopilot ESP-IDF compile-only, независимая проверка diff и отсутствия секретов; без сети, Dahua, Flash, USB, eFuse, изменений в \`app_main\` и реальных удалений. Цель этого этапа — доказать свойства model; **не** доказать production auto-delete или API Dahua.

Источники для будущей проверки точного метода: публичный Dahua \`API of HTTP Protocol Specification\` (CGI), https://wvthoog.nl/downloads/DAHUA_HTTP_API_3.26.pdf; RPC2 (неофициальная выборка) https://github.com/H3xano/dahua-rpc-api/blob/main/modules/10-security-users.md. Различать CGI от RPC2.
