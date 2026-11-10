# TASKS — план разработки Dahua Guard S3
Дата: 2026-10-29. Статусы: DONE (с доказательством), TODO, IN_PROGRESS, BLOCKED.
Приоритет безопасности выше сроков. «DONE» запрещён без указанной проверки.

## Этап 0 — база проекта
| ID | Статус | Зависит от | Задача и критерий приёмки |
| --- | --- | --- | --- |
| T-001 | DONE | — | Создать AGENTS.md, PRD.md, ARCHITECTURE.md, TASKS.md, DECISIONS.md, STATUS.md; проверить наличие и содержимое |
| T-002 | TODO | T-001 | Согласовать список фактических требований и отдельное решение о auto-delete; зафиксировать расхождения |
| T-003 | DONE | T-001 | Подготовить .gitignore с исключением дампов, ключей, локальных настроек, сборок и логов; проверить секреты; затем инициализировать Git и создать безопасный первый коммит |
| T-005 | DONE | T-003 | Создан приватный idenisfomin/dahua-watch-esp32, проверена видимость Private через GitHub, выполнен push main; локальный и удалённый SHA 983a39680aa0a32f37c42ea2f8334102bbf0793e совпали, в первом коммите 16 файлов |
| T-004 | IN_PROGRESS | T-001 | Снять паспорт платы: маркировка модуля, USB, чип/ревизия, Flash/PSRAM, pinout, boot mode; записать вывод инструментов без персональных данных |

## Этап 1 — воспроизводимый стенд
| ID | Статус | Зависит от | Задача и критерий приёмки |
| --- | --- | --- | --- |
| T-101 | DONE | T-004 | ESP-IDF v5.5.6/SHA 880a203; приложение собрано; резервирование Flash 16 МБ подтверждено, idf.py flash и esptool verify-flash успешны, два аппаратных запуска через UART с корректной диагностикой и без panic (2026-10-29; подробности в STATUS.md) |
| T-102 | BLOCKED | T-004 | Целевая модель **DHI-NVR2216-I**, а действующий тестовый стенд — **DHI-XVR5104C-S2** на HTTP в общей сети. Firmware/build неизвестны; доступность RPC2/HTTPS не подтверждена. HTTP+CGI указан в паспорте XVR. [Матрица](docs/DAHUA_COMPATIBILITY_MATRIX.md); только разрешённые read-only проверки |
| T-103 | TODO | T-101,T-102 | Утвердить контракты, обработку ошибок, тайм-ауты, состояния и лимиты памяти; тестовые фикстуры согласовать с реальными ответами |
| T-104 | IN_PROGRESS | T-101 | T104-A/B/C и T104-D1 DONE: 8 МиБ PSRAM @40 МГц, два HIL T104-C, два HIL T104-D1 (internal heap/stack), все PASS. Открыты T104-D2 (Wi-Fi/TLS нагрузка), E/F/G (OTA-разметка, миграция/откат, review). [STATUS](STATUS.md), [план](docs/T104_PSRAM_MEMORY_OTA_PLAN.md) |
| T104-C | DONE | T104-A/B | Прошивка `1c8eed0`: два HIL-запуска, каждый — 7 МиБ одновременно, 18 успешных проверок шаблонов, 140206080 сравнений, 0 ошибок и неожиданных OOM; heap восстановлен. [Протокол](docs/T104C_PSRAM_TEST_PLAN.md) |
| T104-D | IN_PROGRESS | T104-C | D1 DONE: два HIL-прогона internal heap/stack/fragmentation PASS после двух полных T104-C, 3 цикла каждый, восстановление heap, watermark 1840 байт. D2 (реальные Wi-Fi/TLS/Dahua/Telegram нагрузки) ещё не выполнен. [Протокол](docs/T104D_INTERNAL_HEAP_PLAN.md) |
| NP09-H05 | BOUNDED HIL PASS | NP08 | Не «DONE»: один физический прогон success-пути (2026-11-08), см. разбор по измерениям в [отчёте аудита](docs/NP09_H05_INDEPENDENT_AUDIT_20261108.md) и [STATUS](STATUS.md). Открыто: W07 на железе (счётчики SDK unregister/delete), error-путь, timeout хука, доставка callback. Restore Flash подтверждён readback. Production BLOCKED |

## Этап 2 — безопасный read-only MVP
| ID | Статус | Зависит от | Задача и критерий приёмки |
| --- | --- | --- | --- |
| T-201 | IN_PROGRESS | T-103 | T201-A state machine, T201-B RAM-only STA adapter; T201-C host fault-injection: 6 подтверждённых сценариев отказов, но воспроизведён ABA-риск позднего GOT_IP при повторном адресе netif. T201-D блокирует повторный lifecycle/connect (вариант C); реальный STA HIL, безопасный reconnect, secure provisioning, SNTP/DNS и boot activation остаются блокерами. [T201-C](docs/T201C_STA_LIFECYCLE_FAULTS.md) |
| T-201-D | BLOCKED | T-201-C | Офлайн исследование и containment C выполнены: один lifecycle/connect за boot, stale не создаёт второй ONLINE; ASan/UBSan, analyzer, регрессии и IDF build PASS. Безопасный restart/reconnect, FR-01 и production activation BLOCKED до доказанного барьера и HIL. [Отчёт](docs/T201D_STA_EVENT_CORRELATION.md) |
| T-202 | BLOCKED | T-103,T-102,T-201 | Офлайн подготовлены RPC2 read-only state machine и HTTPS-only adapter с обязательным CA/hostname, ограничением 16 КиБ, logout cleanup и fail-closed. Host-тесты с негативными сценариями, но реальный XVR/NVR API, Wi-Fi STA, provisioning, TLS HIL не проверены. [Отчёт](docs/T202_READONLY_RPC2_OFFLINE.md). 2026-11-08: `--tls-check`, trace, oracle R01–R22/M01–M19 HOST PASS; live NOT RUN — [preflight](docs/T202_DAHUA_REAL_READONLY_PREFLIGHT.md) |
| T-203 | TODO | T-202 | Детектор изменений пользователей: baseline, dedup, fail-closed, unit/integration tests |
| T-204 | TODO | T-103 | HTTPS Telegram и ограниченная очередь с backoff; тесты TLS/timeout/reboot/переполнения |
| T-205 | TODO | T-203,T-204 | Сквозной тест: создать/удалить тестового пользователя вручную → событие → Telegram; сохранить протокол испытания |
| T-206 | TODO | T-202 | Исследовать log API Dahua и качество покрытия событий; явно описать пробелы |

## Этап 3 — усиление безопасности
Дополнение T-201-B (2026-10-30): офлайн-исправление прямого abort helper и
cleanup выполнено; негативные host/санитайзеры/Clang/IDF сборка PASS.
Полная отказоустойчивость SDK и HIL остаются открытыми; T-201 не закрыта.
[Матрица отказов и остаточные риски](docs/T201B_STA_INIT_RECOVERY.md).

| ID | Статус | Зависит от | Задача и критерий приёмки |
| --- | --- | --- | --- |
| T-301 | TODO | T-101,T-103 | Безопасная первичная настройка, контроль физического доступа, ротация индивидуальных секретов; отрицательные тесты |
| T-302 | TODO | T-301,T-104 | NVS Encryption + план безопасного provisioning; подтвердить невозможность прочитать секреты из тестового дампа |
| T-303 | TODO | T-104,T-302 | Сконструировать signed OTA/TLS/rollback; испытать корректное/испорченное обновление и внезапное отключение питания |
| T-304 | BLOCKED | T-303 | На отдельной тестовой плате испытать Secure Boot v2, Flash Encryption, eFuse и anti-rollback. Нужны отдельное разрешение и процедура восстановления |
| T-305 | TODO | T-201,T-202,T-204 | Проверить сегментацию VLAN/ACL, риск MITM и отсутствие входящих сетевых сервисов |
| T-306 | TODO | T-205,T-302,T-303 | Независимое security review и регрессионный набор перед клиентским релизом |

## Этап 4 — дополнительные функции
| ID | Статус | Зависит от | Задача и критерий приёмки |
| --- | --- | --- | --- |
| T-401 | BLOCKED | T-205,T-306 | Оценить допустимость auto-delete на выбранной Dahua; отдельное разрешение, защита системных пользователей, rate-limit и сценарии восстановления |
| T-402 | TODO | T-004 | При необходимости оценить датчик вскрытия: выбор корпуса/GPIO/датчика, питание и ложные срабатывания |
| T-403 | TODO | T-306 | Клиентская инструкция установки, восстановления, замены устройства и отзыва секретов |

## Как завершать задачу
Для каждой DONE: отметить коммит/изменённые файлы (если Git существует), команду и фактический результат теста, железо/версию SDK, дату, ошибки, ограничения и следующую зависимость. Переносить факты в STATUS.md.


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


## T201-G — IN_PROGRESS

Зависимости T201-F. Standalone S3 diagnostic target создан и собран,
production изолирован. Host observer/gate ASan/UBSan/TSan/Clang и регрессии PASS.
Критерии остатка: полный controller SDK fault harness для всех 20 сценариев;
затем отдельное аппаратное разрешение и HIL. Никакого снятия production guards.
[Матрица](docs/T201G_S3_WIFI_DIAGNOSTIC.md).


## T201-G1 — DONE (офлайн scope), HIL BLOCKED

Общий firmware controller покрыт 34 process-isolated host сценариями,
ASan/UBSan/TSan/Clang PASS, diagnostic IDF build и production regressions PASS.
Тестируются public return errors и retained-resource fail-closed policy,
а не внутренний SDK rollback. Hardware/SDK-private свойства UNKNOWN.
T-201 в целом не завершена; следующий этап — отдельно разрешённый diagnostic HIL.
[Матрица всех 40 требований](docs/T201G1_CONTROLLER_FAULT_INJECTION.md).

## T201-G1.1 — DONE (офлайн scope), HIL BLOCKED

Зависимость T201-G1. Test-first S50 FAIL→PASS, phase guards late CONNECTED/GOT,
синхронный сброс flags STOP/DISCONNECT. 49 controller scenarios и все прежние
host regressions PASS; ASan/UBSan/TSan/Clang, обе IDF сборки и production isolation
проверены. Source correlation, physical radio-off и безопасный production
reconnect не подтверждены. T-201 остаётся открытой; hardware требует отдельного
разрешения и HIL-плана. [Результаты](docs/T201G11_LATE_WIFI_EVENTS.md).

## FR-01 — PARTIAL / hardware recovery NOT VERIFIED

Зависимости T201-C/D/E/F/G1.1/H. Выполнены Architecture & Proof, предварительный
oracle, контрпример на реальном controller, ограниченная policy варианта C,
host/sanitizer/analyzer и три compile checks. Это не production recovery:
NETWORK_VALIDATED/gate-open, reset/ledger/credentials/transport adapters отсутствуют.
Критерии остатка: доказать source/reset boundary, durable budget и конфигурацию,
bounded cancel/shutdown, затем подтвердить AP off/on recovery на отдельной S3.
Не закрывать T-201 или FR-01 по результату запрета повторов либо успешной сборки.
[Матрица20 сценариев](docs/FR01_RECOVERY_VERIFICATION.md).

## FR-01/P2 — PARTIAL / isolated contracts verified

Зависимость FR-01 proof stage. Выполнены: исправление runner без rg, длительная
slow-slot policy без permanent AP-outage budget stop, ledger serialization и
crash oracle, transport drain contract, pinned SDK storage/restart research,
отдельный review, sanitizers/analyzer,3 builds и production regressions.
Локальные контракты проверены; storage/network/reset adapters и их композиция
не реализованы. Критерии остатка: durable backend+power-cut tests, credential
continuity/security, bounded I/O retirement/shutdown, source validation и
восстановление без reboot по PRD. После этого отдельное разрешение на HIL.
FR-01/T-201 не завершены. [Матрица PASS/BLOCKED/NOT RUN](docs/FR01_P2_VERIFICATION.md).

## FR-01/P4 — host-only owner coordinator (2026-11-03)

| ID | Статус | Критерий и доказательство |
|---|---|---|
| FR01-P4-OFFLINE | DONE (модель), HIL NOT RUN | Предварительный oracle, sync P3 expiry -> revoke P2, stale ticket, sticky fault; ASan/UBSan/Clang, independent enum/TSan, compile-only ESP-IDF и isolation — PASS; docs/FR01_P4_VERIFICATION.md |
| FR01-P5-REAL-ADAPTERS | BLOCKED | Реальные ESP-IDF reconnect без reboot, FreeRTOS owner, runtime retries, TLS verification, TCP/TLS/RPC cancellation, HIL на отдельной ESP32-S3. Код production нельзя менять без отдельного review |

## FR-01/P5 — OFFLINE FreeRTOS owner intent bridge (2026-11-03)

| ID | Статус | Проверка |
|---|---|---|
| FR01-P5-SPEC | DONE | ТЗ docs/FR01_P5_TECHNICAL_SPEC.md и P5 oracle, коммит ДО реализации |
| FR01-P5-OFFLINE | PARTIAL: model/build PASS, HIL NOT RUN | Pure-C owner, xQueueCreateStatic bridge, sticky overflow, ACK timeout, retry intents, cancellation tickets; ASan/UBSan/TSan/Clang, ESP-IDF compile-only build, graph/ELF isolation; docs/FR01_P5_VERIFICATION.md |
| FR01-P5-PRODUCTION | BLOCKED | Не реализованы FreeRTOS scheduling proof, реальный esp_wifi_connect, аутентифицированный TLS, подтверждённый TCP/TLS/RPC cleanup, HIL |

## FR-01/P6 — periodic owner task compile + mock lifecycle (2026-11-03)

| ID | Статус | Приёмка |
|---|---|---|
| FR01-P6-SPEC | DONE | ТЗ docs/FR01_P6_TECHNICAL_SPEC.md и независимый P6 oracle зафиксированы до реализации |
| FR01-P6-OFFLINE | DONE — только host+build | 250ms observation guard; mock resource retire; host ASan/UBSan, отдельный review harness, mutation RED, task SDK compilation, ELF isolation — PASS |
| FR01-P6-HIL | NOT RUN / BLOCKED | Периодическая задача на ESP32, фактические задержки, stack HWM, реальное TCP/TLS cleanup, Wi-Fi recovery без reboot; требуется отдельное разрешение |

## FR-01/P6-HIL — real owner-task periodic telemetry (2026-11-03)

| ID | Статус | Критерий/факт |
|---|---|---|
| FR01-P6-HIL-SPEC | DONE | Предварительные ТЗ и oracle отдельным коммитом 319460c |
| FR01-P6-HIL-OFFLINE | DONE | Atomic task metrics, отдельный ESP-IDF target, host ASan/UBSan/Clang, build/isolation, P1–P5 regressions PASS |
| FR01-P6-HIL-RUNTIME | DONE — только idle HIL | Реальная FreeRTOS task, 12 samples, 121 wakes, max gap 100ms, min stack free 3332B; HIL PASS |
| FR01-P6-HIL-ROLLBACK | DONE — Flash verified | Original factory 1MiB restore verify PASS, partition verify PASS, UART app identity PASS |
| FR01-P6-HIL-PRODUCTION | BLOCKED | Heap trend, Wi-Fi/TLS/Dahua runtime, callback lifetime, I/O retirement, loss/rejoin HIL и end-to-end мониторинг после отката НЕ проверены; FR-01 PARTIAL |

[Подробности](docs/FR01_P6_HIL_VERIFICATION.md).

## S3-M1 — минимальный fail-closed account alert transaction (2026-11-03)

| ID | Статус | Проверка |
| --- | --- | --- |
| S3-M1-ORACLE | DONE | ТЗ и независимый oracle записаны коммитом 642872c до реализации |
| S3-M1-RAM-CONTROLLER | DONE, host-only | Изменения add/remove/group/case; commit после полного ACK; invalid snapshots не продвигают baseline; 1024 matrix/2432 notifications, ASan/UBSan/Clang PASS |
| S3-M1-S3-COMPILE | DONE, compile-only | S3 IDF v5.5.6 .bin 204720 bytes; 11 host regression runners PASS; C3 не меняли |
| S3-M2-PRODUCTION | BLOCKED | Real complete Dahua snapshot, authenticated approval, Telegram HTTPS+Bot API ACK, secure provisioning, durable outbox, Wi-Fi no-reboot recovery/HIL |

[Review](docs/S3_ACCOUNT_MONITOR_STAGE1_VERIFICATION.md).

## S3-M2A — Telegram ACK/HTTPS compile-only (2026-11-03)

| ID | Статус | Критерий и доказательство |
| --- | --- | --- |
| S3-M2A-ORACLE | DONE | ТЗ+независимый oracle в 525ff55 до реализации |
| S3-M2A-REPLY-CODEC | DONE, host-only | JSON UTF-8/control escaping, strict matching chat.id/message_id/ok, 4000 malformed fuzz, ASan/UBSan/Clang PASS |
| S3-M2A-HTTPS-ADAPTER | DONE, mock+compile-only | Certificate bundle/hostname, 5s I/O+15s budget checks, no redirects/retries, fault scenarios PASS, pinned ESP-IDF build PASS |
| S3-M2A-LOGGING-GATE | DONE, conditional compile | Explicit reject SDK LOG_MAXIMUM_LEVEL>3 because HTTP_CLIENT DEBUG logs URI with token; negative compile test PASS |
| S3-M2B-LIVE-INTEGRATION | BLOCKED | Secure provisioning, actual Dahua complete snapshot, durable outbox, network cancellation/FR-01, real Telegram TLS and security HIL |

[Ревью и evidence](docs/S3_M2A_TELEGRAM_VERIFICATION.md).

## S3-M2B-1 — очередь уведомлений, RAM-модель (2026-11-03)

| ID | Статус | Критерий / фактический результат |
| --- | --- | --- |
| S3-M2B1-ORACLE | DONE | ТЗ+independent oracle коммит 0b2d102 до кода |
| S3-M2B1-BOUNDED-RETRY | DONE host-only | 8 попыток, backoff 1/2/4/8/16/32/60s, EXHAUSTED retains pending; ASan/UBSan/Clang PASS |
| S3-M2B1-STALE/REVOKE | DONE model-only | ID/token matching, io_retired=required, STALLED blocks retries, clock/overflow fail closed |
| S3-M2B1-INDEPENDENT-MATRIX | DONE host-only | 65536 patterns (58975 ACK, 6561 retained), existing 13 regression runners PASS |
| S3-M2B1-IDF | DONE compile-only | ESP-IDF v5.5.6 S3 .bin 204720; no app_main linkage, no HIL |
| S3-M2B2-DURABILITY | BLOCKED / next | Authenticated provisioning, encrypted atomic persistent backend, crash/power-cut oracle, real network-owner+HIL; no plain NVS fallback |

[Evidence/review](docs/S3_M2B1_RAM_OUTBOX_VERIFICATION.md).

## План S3-N1..N7 — документация и future gates (2026-11-03)

Статусы ниже **PLANNED/BLOCKED**, не DONE. Основной единый запрос и документация:
[master prompt N1–N7](docs/S3_UNIFIED_MASTER_PROMPT.md). Исходный детальный план:
[семь этапов](docs/S3_SEVEN_STAGE_EXECUTION_PLAN.md),
[чек-лист первых четырёх](docs/S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md).
[чек-лист N5–N7](docs/S3_STAGES_5_7_IMPLEMENTATION_GUIDE.md).

| ID | Статус | Зависимость / критерий приёмки |
| --- | --- | --- |
| S3-N1-SECURE-PROVISIONING | PLANNED / BLOCKED | T-301/302; authenticated pairing, validated schema, защищённый store, ротация; HIL безопасности отдельно |
| S3-N2-DURABLE-OUTBOX | PLANNED / BLOCKED | M1/M2B-1 + N1; durable staged/ACK/baseline и power-cut oracle; текущий M1 ACK меняет baseline в RAM немедленно |
| S3-N3-WIFI-OWNER | PLANNED / BLOCKED | FR-01/P3–P6 + N1; реальный socket/TLS retirement и AP off/on recovery без reboot |
| S3-N4-S3-TELEGRAM-HIL | PLANNED / BLOCKED | N1+N3, N2 для account alerts; тестовое сообщение *с S3*, TLS rejection и no false ACK |
| S3-N5-DAHUA-READONLY | PLANNED / BLOCKED | N1+N3; реальная Dahua модель/firmware, read-only, доказанная полнота snapshot |
| S3-N6-ALERT-E2E | PLANNED / BLOCKED | N2+N4+N5; owner-approved baseline, test account detection, retained pending, Telegram ACK |
| S3-N7-RELEASE-HARDENING | PLANNED / BLOCKED | N1–N6; независимый security/HIL, signed OTA/rollback, irreversible eFuse только после согласования |

## Автономная offline-реализация мастер-плана N1/N2 (2026-11-03)

| ID | Факт. статус | Доказательство / что осталось |
| --- | --- | --- |
| S3-N1A-POLICY-MODEL | DONE HOST+BUILD ONLY | d39c2fe oracle, f97c1d6 код; auth/TTL/schema/clock/4000 fuzz, ASan/UBSan/Clang, ESP-IDF PASS; 19 regression runners PASS |
| S3-N1B-BACKEND-DECISION | DESIGN ONLY | docs/S3_N1B_PROVISIONING_BACKEND_DECISION.md; vendor security2 research, NVS keys/eFuse NOT TESTED |
| S3-N1-COMPLETE | BLOCKED | Реальная авторизация владельца, CSPRNG/device identity, hardware key store, secure provisioning, HIL, rotation/revoke |
| S3-N2A-CHECKPOINT-ORDER | DONE HOST+BUILD ONLY | 6afc9c4 oracle, 646897b code; ACK only after mock persist, incomplete/corrupt/reboot tests PASS |
| S3-N2-DURABILITY | BLOCKED | Encrypted atomic versioned NVS codec/backend, real power cut, secure recovery; outbox M2B пока вызывает M1 ACK напрямую |
| S3-N3..N7 | PLANNED/BLOCKED | Без hardware security/network-owner/Dahua completeness пока только offline design/test возможен; реальные испытания НЕ ЗАПУСКАЛИСЬ |

[Master instructions](docs/S3_UNIFIED_MASTER_PROMPT.md).

## S3 Autopilot CI-like runner (2026-11-03)

| ID | Факт. статус | Evidence |
| --- | --- | --- |
| S3-AUTO-01-OFFLINE | DONE HOST/BUILD | tools/s3_autopilot.py, 19 host PASS + build PASS; 19 unit PASS, docs/S3_AUTOPILOT_VERIFICATION.md |
| S3-AUTO-02-INSPECT-S3 | UNIT-TESTED / HIL NOT RUN | Read-only esptool chip-id/get-security-info; explicit serial port/reset gate |
| S3-AUTO-03-DAHUA-TCP-PROBE | UNIT-TESTED / NETWORK NOT RUN | Private IPv4, single TCP connect; not Dahua RPC/API |
| S3-AUTO-04-SECURITY-RELEASE | BLOCKED | No eFuse/Flash writes, no Dahua mutation, N1–N7 release gates remain open |

## S3-N1B0 — аппаратный security-preflight (2026-11-03)

| ID | Статус | Результат / следующее условие |
| --- | --- | --- |
| S3-N1B0-ORACLE | DONE | ТЗ и независимая матрица в docs/S3_N1B0_SECURITY_POSTURE_TECHNICAL_SPEC.md; коммит a52de76 до кода |
| S3-N1B0-FAIL-CLOSED | DONE HOST | 7 evidence-полей, точные deny reasons, 4096 corruption tests; ASan/UBSan/Clang PASS |
| S3-N1B0-IDF-PROBE | DONE COMPILE-ONLY | ESP-IDF runtime API и compile flags; при NVS/config off не допускает активацию; ELF runtime не связан |
| S3-N1B0-REGRESSION | DONE HOST/BUILD | 20/20 host scripts + IDF build = 21/21; Python autopilot unit 19/19; .bin 204720 B |
| S3-N1B1-SECURE-STORE | BLOCKED | Hardware-protected keys, encrypted NVS init/write/readback, owner identity + HIL/rollback не реализованы |
| S3-N1-N7-PRODUCTION | BLOCKED | Вся S3 сеть, Dahua/Telegram HIL, durable outbox, OTA/fuses требуют отдельных gates |

[Verification](docs/S3_N1B0_SECURITY_POSTURE_VERIFICATION.md).

## S3-N1B1 + N2B0 follow-up (2026-11-03)

| ID | Статус | Проверенный результат / следующий gate |
| --- | --- | --- |
| S3-N1B1-SDK-HMAC-PREINIT | COMPILE-ONLY | No plaintext fallback, HMAC existing-key read path, dedicated guard_sec partition; sdkconfig OFF, no runtime |
| S3-N1B1-FULL | BLOCKED | Реальный secure NVS partition, eFuse HMAC key, owner identity, key rotation, secure readback/power-cut HIL |
| S3-N2B0-RECOVERY-MODEL | HOST PASS | 2-slot selector, epoch/generation floor, 2000 corruption scenarios, ASan/UBSan/Clang |
| S3-N2B-DURABLE | BLOCKED | Real AEAD payload, Flash atomics, trusted anti-rollback floor, M1/M2B wiring, power-cut HIL |
| S3-N3 | BLOCKED | Existing wifi_sta_service lifecycle reboot-only; real no-reboot recovery and socket retirement unverified |
| S3-N4-N5 | NOT RUN | S3 Telegram TLS HIL and Dahua full snapshot require authorized hardware + N1/N3 |
| S3-AUTOPILOT-N1B1-N2B0 | HOST+BUILD PASS | 21 host runners + ESP-IDF build = 22/22 PASS; 19 Python unit PASS |

[Detailed evidence](docs/S3_N1B1_N2B0_OFFLINE_VERIFICATION.md).

## S3-N2B1 — canonical checkpoint codec и host-only ACK bridge (2026-11-03)

| ID | Статус | Подтверждение / ограничение |
| --- | --- | --- |
| S3-N2B1-SPEC | DONE | 23 исходных сценария до кода, commit 423457f; O24–O25 добавлены по RED/coverage; scoped prompt |
| S3-N2B1-CODEC | HOST PASS | Canonical LE V1, <=27816 B, snapshots, pending, cursor, epoch/gen; shape-only, MAC/AEAD отсутствует |
| S3-N2B1-M2B-BRIDGE | HOST PASS | Optional ACK callback routes to N2A; fail-closed on persist ambiguity and false callback; RED→GREEN regression |
| S3-N2B1-REGRESSIONS | HOST+BUILD PASS | 22 host runners + ESP-IDF build 23/23; 19 autopilot Python unit tests; sanitizer/analyzer PASS |
| S3-N2B2-DURABILITY | BLOCKED | Real encrypted/authenticated two-slot store, commit marker, trusted floor, N1 hardware credentials and physical power-cut HIL |
| S3-N3..N7 | BLOCKED/NOT RUN | No active Wi-Fi, Dahua/Telegram, production monitoring or hardware security tests |

Evidence: docs/S3_N2B1_OFFLINE_VERIFICATION.md.

## S3-N1B2/N2B2 — следующий этап (документация-only, 2026-11-03)

| ID | Статус | Критерий/следующее действие |
| --- | --- | --- |
| S3-N1B2-SPEC | DESIGN DOCUMENTED | Key/store preflight, owner binding, no plaintext fallback, hardware source of trust; [ТЗ](docs/S3_N1B2_N2B2_TECHNICAL_SPEC.md) |
| S3-N1B2-KEY-ADR | NOT STARTED / P0 | Реальный HMAC eFuse purpose, отдельный AEAD key, lifecycle, ротация и восстановление |
| S3-N2B2-CRYPTO-ADR | NOT STARTED / P0 | Versioned authenticated envelope, independently verified AEAD, nonce policy |
| S3-N2B2-FLOOR-ADR | NOT STARTED / P0 | Независимый monotonic generation floor, atomics, rollback recovery |
| S3-N1B2-N2B2-ORACLE | DESIGN DOCUMENTED | 18 N1 + 32 N2 host, 12 HIL scenarios; [oracle](docs/S3_N1B2_N2B2_TEST_ORACLE.md) |
| S3-N1B2-N2B2-HOST | NOT RUN | Будущие mocks, ASan/UBSan/Clang, negative matrix |
| S3-N1B2-N2B2-SDK | NOT RUN | ESP-IDF 5.5.6 compile-only, без app_main activation |
| S3-N1B2-N2B2-HIL | BLOCKED | Отдельный стенд, владелец, разрешение, recovery/backup, Flash/eFuse/power-cut |
| S3-N2-PRODUCTION | BLOCKED | Device credentials, authenticated storage, trusted rollback floor, durable retry ledger и HIL |

Это только документация — в этом сеансе не выполнялись N1B2/N2B2 tests,
сборка новой прошивки и какие-либо аппаратные или сетевые операции.

## S3-N1B2 offline model — частичное выполнение (2026-11-03)

| ID | Статус | Подтверждение / ограничение |
| --- | --- | --- |
| S3-N1B2-KEY-ADR | OPEN / P0 | Выполнен анализ альтернатив hardware key/floor; решение о production root of trust НЕ принято. [ADR](docs/S3_N1B2_N2B2_KEY_FLOOR_ADR.md) |
| S3-N1B2-HOST-PREFLIGHT | HOST MODEL PASS | C11 fail-closed guard, 10 000 malformed inputs; все доказательства только TEST_FAKE, не production |
| S3-N1B2-HOST-LIFECYCLE | HOST MODEL PASS | 11 сценариев ошибок и partial registration; sticky BLOCKED, ASan/UBSan/Clang PASS |
| S3-N1B2-SDK-COMPILE | PASS (compile-only) | ESP-IDF v5.5.6 build и 23 host runners: полный offline autopilot 24/24 PASS; новая модель не вызывается из app_main |
| S3-N1B2-REAL-SECURE-STORE | BLOCKED | owner/key provenance, настоящий authenticated readback, реальные eFuse/NVS/Flash состояния и HIL |
| S3-N2B2-AEAD/FLOOR/DURABLE | BLOCKED | Не выбран AEAD domain/nonce/independent rollback floor; N2B2 crypto/commit code НЕ реализован |
| S3-N1B2-N2B2-HIL | NOT RUN | Отдельное разрешение на конкретную тестовую ESP32 и операции обязательно |

[Доказательства и непокрытые N1/N2 oracle](docs/S3_N1B2_HOST_MODEL_VERIFICATION.md).
Этот новый раздел дополняет вышеуказанную историческую строку
«документация-only», а не переписывает её.

## S3-N2B2 — host AES-GCM authenticated two-slot (2026-11-03)

| ID | Статус | Подтверждение / остаётся |
| --- | --- | --- |
| S3-N2B2-AEAD-ADR | HOST DESIGN DONE | В коммите 6f44275 зафиксированы wire V2, AES-256-GCM/AAD/marker, nonce/floor P0 и независимый C01–C25 oracle |
| S3-N2B2-HOST-AEAD | HOST PASS | Published AES-256-GCM KAT, authenticated 80-byte header, ciphertext/tag tamper, bounded N2B1 codec, ASan/UBSan/Clang |
| S3-N2B2-HOST-TWO-SLOT | HOST PASS | Marker, slot alternating/erase+verify, readback, G==external fake floor, 12 fault variants, third-slot crash, rollback/replay/10k mutations |
| S3-N2B2-IDF | COMPILE-ONLY PASS | Три ESP-IDF 5.5.6 объекта; ELF 0 N2B2 symbols; app_main не менялся |
| S3-N2B2-REGRESSIONS | PASS | 24 host runners + 1 ESP-IDF build = 25/25; Python unit 19/19; binary 204720 B |
| S3-N2B2-REAL-KEY-NONCE-FLOOR | BLOCKED/P0 | Не существует проверенного device-bound key, persistent unique nonce и независимого nonrollback floor |
| S3-N2B2-DURABLE-HIL | NOT RUN/P0 | Реальные partition/NVS/Flash, power-cut, wear, PSRAM+TLS, independent audit, M2B retry ledger, N2A production receipt |
| S3-DAHUA-READONLY-AUTH | NEXT / CONSENT-GATED | Начать с контрактной проверки HTTPS и тестовой учётной записи лабораторного DHI-XVR5104C-S2; HTTP в общей LAN = MITM risk |

[ТЗ/ADR](docs/S3_N2B2_AESGCM_HOST_ADR.md),
[oracle](docs/S3_N2B2_HOST_TEST_PLAN.md),
[отчёт](docs/S3_N2B2_AESGCM_OFFLINE_VERIFICATION.md).
S3-N1..N7 в целом НЕ завершены. Реальной защищённой Flash
и production monitoring всё ещё нет.

## T-202-H1 — Mac-only HTTPS read-only auth preflight (2026-11-03)

| ID | Статус | Подтверждение и блокеры |
| --- | --- | --- |
| T202-H1-SPEC | DONE | Документ с критериями до кода, commit 1e68ef1; только read-only HTTPS |
| T202-H1-CLI | HOST PASS | Mac native TLS-only tool, private IPv4, cert-host, CA, local TTY + explicit --allow-live; не производит live действий без подтверждённого запуска |
| T202-H1-NEGATIVES | HOST PASS | 8 Python test groups, ASan/UBSan/Clang; сохранён RED→GREEN тест неканонического IPv4 |
| T202-H1-REGRESSION | PASS | Full autopilot 25 host runners + ESP-IDF build = 26/26 PASS, Python autopilot 19/19, .bin 204720 B |
| T202-H1-LIVE-XVR | BLOCKED/NOT RUN | Не проверены XVR HTTPS/CA/firmware, реальный маршрут, тестовый read-only аккаунт; не передавать credentials через LAN HTTP |
| T202-H1-S3-AUTH | NOT RUN | Прототип ESP32-S3 app_main по-прежнему PSRAM diagnostic; работа с Dahua не активирована |
| T202-H1-SAFE-ROLE | BLOCKED | Реальные права чтения userManager.getUserInfoAll и полнота ответа конкретной firmware не проверены |

[Отчёт](docs/T202_READONLY_AUTH_HOST_PREFLIGHT_VERIFICATION.md).
Следующий шаг: отдельный контролируемый live read-only HTTPS тест
после подтверждения CA/hostname/routes и безопасной учётной записи.
В рабочие регистраторы/ESP32 не вносились изменения.

## S3-AD1 — главный автономный контур удаления, 2026-11-04

| ID | Статус | Подтверждение / критерий |
| --- | --- | --- |
| AD1-SPEC | DONE | docs-first 574abd7; model-only states, quota, oracle и границы допуска |
| AD1-MODEL | OFFLINE PASS | Код `s3_autodelete_model.[ch]`, без transport/Flash/Dahua/production caller |
| AD1-TESTS | HOST PASS | 10 групп AD01–AD16+; ASan/UBSan, Clang Analyzer, негативные сценарии |
| AD1-REGRESSION | OFFLINE PASS | Autopilot 27/27 PASS, ESP-IDF v5.5.6 compile-only, 19/19 Python |
| AD1-COMPLETE | BLOCKED | Существующий RPC2 parser возвращает только `validated_complete=0` |
| AD1-DELETE-API | BLOCKED | Точный write API и reserved/protected flags для реальной firmware не проверены |
| AD1-DURABLE-LEDGER | NOT IMPLEMENTED | Нет authenticated intent/outcome, quota across restart, power-cut HIL |
| AD1-NETWORK | P0/BLOCKED | В HTTP без VLAN и запрета публичного входа остаётся MITM риск |
| AD1-PRODUCTION | OFF | app_main не вызывает модель; real deleteUser НЕ реализован и НЕ исполнялся |

Результат: docs/S3_AD1_AUTONOMOUS_DELETE_HOST_VERIFICATION.md.
FR-11 P0 — продуктовая цель: автономное удаление **после**
однократной безопасной настройки и выполненных gate, без
подтверждения Telegram на каждое действие.

## S3-TGCM1 — Telegram commands, 2026-11-04

| ID | Статус | Критерии / результат |
| --- | --- | --- |
| TGCM1-SPEC | DONE | Документация и oracle до кода, commit cb5dfc0 |
| TGCM1-PARSER | HOST PASS | /start /help /status /users /alerts /mode /pause, строгие owner private ID, bounded malformed/duplicate/overflow rejection |
| TGCM1-HTTPS | HOST/COMPILE PASS | Ограниченный getUpdates, CA+hostname; 401/302/429/500/timeout/oversize fail-closed; compile guard SDK verbose |
| TGCM1-WORKER | HOST PASS | Verified sendMessage ACK before injected durable cursor, /pause safety callback, no auto-delete enabling |
| TGCM1-REGRESSION | OFFLINE PASS | 28/28 offline including ESP-IDF build (повторная проверка после позднего patch см. отчёт) |
| TGCM1-OWNER-PROVISIONING | BLOCKED | Нет защищённых owner user/chat IDs, token source на S3 |
| TGCM1-CURSOR | BLOCKED | Нет authenticated durable getUpdates cursor/boot recovery |
| TGCM1-LIVE | NOT RUN | Нет S3 network owner task, HIL, Telegram token access, setMyCommands menu registration; app_main diagnostic |
| TGCM1-AUTO-DELETE | OFF | Telegram без самостоятельного доступа к Dahua delete/allowlist; FR-11 отдельно заблокирован P0 |

[Подробности](docs/S3_TGCM1_COMMANDS_OFFLINE_VERIFICATION.md).

## S3-TGCM2 — Telegram network-owner и secure cursor (2026-11-04)

| Задача | Статус | Факт/критерий |
| --- | --- | --- |
| TGCM2-SPEC | DONE | docs-first, 033cb2e |
| TGCM2-OWNER | HOST PASS | One owner-loop, persistent cursor callbacks, network epoch/retry, no premature ACK |
| TGCM2-NVS | HOST/COMPILE PASS | Encrypted guard_sec only, HMAC/eFuse + SecureBoot/FlashEnc release gate; текущая конфигурация FAIL-CLOSED |
| TGCM2-MENU | HOST/COMPILE PASS | Static scoped setMyCommands, HTTPS only, без live изменения бота |
| TGCM2-BRIDGE | HOST/COMPILE PASS | Wiring существующих HTTPS sender/getUpdates и NVS; prepare не запускает сеть |
| TGCM2-REGRESSION | HOST/COMPILE PASS | ASan/UBSan, Clang Analyzer; 19 Python tests; 29/29 full offline autopilot, HIL NOT RUN |
| TGCM2-SECRETS | BLOCKED | Реально защищённый owner provisioning token + user/chat ID |
| TGCM2-BOOTSTRAP | BLOCKED | Authenticated initial update ID и durable HIL |
| TGCM2-WIFI/HIL | NOT RUN | Без no-reboot FR-01 и revoked TLS/sockets + аппаратных тестов |
| TGCM2-LIVE | NOT RUN | Без настоящего token, реального Telegram API, меню и прошивки |

[ТЗ](docs/S3_TGCM2_OWNER_CURSOR_SPEC.md),
[отчёт](docs/S3_TGCM2_OWNER_CURSOR_OFFLINE_VERIFICATION.md).

## S3-TGCM3 — protected Telegram owner bootstrap + HIL preflight (2026-11-04)

| ID | Статус | Подтверждение |
| --- | --- | --- |
| TGCM3-SPEC | DONE | docs-first `f0e1ee4`, правила/оракул до кода |
| TGCM3-MODEL | HOST PASS | One-shot credentials/cursor; fail-closed, secret wiped, production false |
| TGCM3-NVS | HOST/COMPILE PASS | guard_sec only; once owner write+cursor seed, owner gen binding, no overwrite, Kconfig OFF fails without I/O |
| TGCM3-NO-RESET-USB | PASS presence only | /dev/cu.USB_SERIAL_REDACTED виден; порт не открывался |
| TGCM3-BACKUP | EXISTS | 16 MiB, owner 600; hash verified, hardware rollback NOT TESTED |
| TGCM3-REGRESSION | HOST/BUILD PASS | 19 Python tests, TGCM3 ASan/UBSan/Clang, итоговый offline autopilot 30/30 PASS, HIL NOT RUN |
| TGCM3-LIVE-HIL | NOT RUN | Программирование, reset, secure eFuse/NVS/Flash, power-cut и Telegram сеть не выполнялись |
| TGCM3-OWNER-PROOF | BLOCKED | Нет независимой crypto owner authorization и physical gate |
| TGCM3-CURSOR-ORIGIN | BLOCKED | Нужен authenticated initial Telegram cursor, не брать из недоверенного update |
| TGCM3-PRODUCTION | BLOCKED | Single-app и security flags OFF, нет recovery/HIL; app_main diagnostic |

[Отчёт](docs/S3_TGCM3_PROVISIONING_PRECHECK_VERIFICATION.md).

## S3-TGCM4 (2026-11-04)

| ID | Статус | Приёмка / остаток |
|---|---|---|
| TGCM4-SPEC | DONE | 808a73a, oracle до реализации |
| TGCM4-A | HOST/COMPILE PASS | HMAC session, bounds/replay; physical/entropy/coordinator BLOCKED |
| TGCM4-B | HOST/COMPILE PASS | Protected init evidence, pause storage; actual keys/security/authenticated state/floor BLOCKED |
| TGCM4-C | HOST PASS | Exact owner/cursor/pause boot load, output wipe, partial fail-closed; power-cut NOT RUN |
| TGCM4-D | OFFLINE PASS | Gate recheck + TGCM regression; FR-01 real transport and Telegram NOT RUN |
| TGCM4-VERIFY | PASS | ASan/UBSan/Clang, Python19/19, Autopilot31/31, target security-ON compile |
| TGCM4-HIL | BLOCKED | Separate plan/consent; no device operations |

[ТЗ](docs/S3_TGCM4_OWNER_RECOVERY_SPEC.md),
[oracle](docs/S3_TGCM4_TEST_ORACLE.md),
[результаты](docs/S3_TGCM4_OWNER_RECOVERY_VERIFICATION.md).

## S3-UART-R1 — разрешённая диагностика 2026-11-05

| ID | Статус | Результат |
| --- | --- | --- |
| UART-R1-PORT | PASS | Один 115200 open/close, без TX/Flash/eFuse/NVS |
| UART-R1-BOOT | OBSERVED | Boot signatures x2; возможен reset при открытии; причина не установлена |
| UART-R1-CHIP | UART VERIFIED | ESP-IDF v5.5.6; 2 cores, revision 2 |
| UART-R1-PSRAM | PARTIAL HIL | PSRAM initialized 8MiB, 4 small PASS и pattern PASS; конец T104C/D не получен |
| UART-R1-SECURITY | NOT RUN | ROM/get-security-info/eFuse/NVS, требуется отдельное разрешение |
| UART-R1-TELEGRAM | NOT RUN | Diagnostic firmware, без live bot и Dahua |
| UART-R1-COMMIT | DOC ONLY | Код приложения не менялся, raw UART не сохранялся |

[Протокол](docs/S3_UART_READONLY_HIL_20261105.md).

## S3-SEC-ROM-A1 — security inventory / ROM preparation (2026-11-05)

| ID | Статус | Подтверждение |
|---|---|---|
| SEC-ROM-SPEC | DONE | e96240a, до non-invasive checks |
| SEC-ROM-PREFLIGHT | PASS | Git/SDK/tools, USB metadata/lsof, backup checksum |
| SEC-ROM-COMMANDS | OFFLINE VERIFIED | exact5.6.0 syntax, selective28 fields virtual only |
| SEC-ROM-ACTUAL | NOT RUN / BLOCKED | R1: ROM/reset/open/read/return permission required |
| SEC-ROM-PRODUCTION | BLOCKED | Actual eFuse, protected NVS/HIL, floor/owner/FR-01 gaps |

[Отчёт](docs/S3_SECURITY_ROM_AUDIT_VERIFICATION_20261105.md),
[план разрешений и восстановления](docs/S3_SECURITY_ROM_DIAGNOSTIC_PLAN_20261105.md).

## S3-SEC-ROM-R1 — разрешённое чтение2026-11-05
Два serial/ROM сеанса разрешены владельцем, tools5.6.0.
03:28:51/03:29:10UTC: security-info и selective28-field summary exit0.
SB OFF, FE OFF, SPI_BOOT_CRYPT_CNT0, WR_DIS/RD_DIS0, SECURE_VERSION0;
KEY_PURPOSE0..5 USER, не доказательство пустых блоков.
HMAC-based protected store hardware gate не проходит.
default-reset entry, no-stub, hard-reset exit выполнены;
post-reset app boot NOT VERIFIED, третьего UART открытия не было.
Flash/NVS/eFuse writes/key generation/security enable НЕ выполнялись.
[Полный протокол](docs/S3_ROM_SECURITY_READ_VERIFICATION_20261105.md).

## S3-TGCM5 — офлайн-кандидат production-профиля (2026-11-05)

| ID | Статус | Критерий / доказательство |
| --- | --- | --- |
| TGCM5-SPEC | DONE | ТЗ/oracle/архитектура до кода; commit 62fcaf7 |
| TGCM5-PROFILE | STRUCTURAL PASS | Кандидат 16 MiB принят IDF gen_esp32part --secure v2; в сборку не включён |
| TGCM5-VALIDATOR | HOST PASS | 31/31 Python; обычный exit 0 при RELEASE_BLOCKED, --require-release exit 3 |
| TGCM5-REGRESSION | HOST/BUILD PASS | Python autopilot 19/19; TGCM4 recovery ASan/UBSan/Clang; диагностическая idf.py build+size |
| TGCM5-EFUSE | BLOCKED | KEY_PURPOSE=USER не доказывает пустоту; provisioning не выполнялся |
| TGCM5-PRODUCTION | BLOCKED | SB/FE реально OFF; нет signed OTA/floor/FR-01/owner coordinator/stop-drain/HIL |
| TGCM5-HIL | NOT RUN | Нет TGCM5 операций с устройством или сбросов |

[Отчёт](docs/S3_TGCM5_VERIFICATION_20261105.md).

## S3-TGCM6 — factory trust и anti-rollback floor (2026-11-05)

| ID | Статус | Критерий / доказательство |
| --- | --- | --- |
| TGCM6-SPEC | DONE | ТЗ/ADR/oracle до кода, commit 355362a |
| TGCM6-TEMPLATE | HOST PASS | 6 symbolic roles; никакого физического назначения |
| TGCM6-FLOOR-MODEL | HOST PASS | Synthetic rollback/power-cut, всегда STOPPED |
| TGCM6-TESTS | PASS | 53/53 TGCM6; 103/103 с TGCM5 и autopilot; TGCM4 recovery ASan/UBSan/Clang |
| TGCM6-BUILD | DIAGNOSTIC PASS | ESP-IDF v5.5.6 idf.py build+size; TGCM6 не включён |
| TGCM6-TRUST-ANCHOR | OPEN/BLOCKED | Нет доказанного independent floor и key custody |
| TGCM6-RECOVERY | BLOCKED | Нет device transactions, authenticated payload, HIL |
| TGCM6-HIL | NOT RUN | Нет доступа/сбросов/прошивки устройства |

[Результаты](docs/S3_TGCM6_VERIFICATION_20261105.md).

## S3-TGCM9 — power-cut recovery model: закрытие офлайн-этапа (2026-11-05)

| ID | Статус | Фактическое доказательство |
| --- | --- | --- |
| TGCM9-ORACLE | DONE | Предварительно документирован `docs/S3_TGCM9_POWER_CUT_ORACLE.md` (commit ab6f0a8) |
| TGCM9-IMPL | HOST PASS | `tools/tgcm9_power_cut_model.py` — только synthetic state machine |
| TGCM9-NEGATIVE | HOST PASS | 32/32 TGCM9, 168 матричных случаев, violations=0; два ранее отсутствовавших input guards |
| TGCM9-REGRESSION | HOST PASS | 185/185 Python + TGCM4 ASan/UBSan/Clang recovery PASS |
| TGCM9-BUILD | DIAGNOSTIC PASS | ESP-IDF v5.5.6 build/size текущей single-app прошивки; TGCM9 не встроен |
| TGCM9-HIL | NOT RUN | Нет physical power cut/Flash/NVS/OTA/eFuse/Telegram/Dahua проверок |
| TGCM9-PRODUCTION | BLOCKED | Независимый hardware floor и recovery/stop-drain не реализованы |

[Верификация](docs/S3_TGCM9_MAC_VERIFICATION_20261105.md).

## S3-TGCM10 — synthetic receipt contract (2026-11-05)

| ID | Статус | Критерий / факт |
| --- | --- | --- |
| TGCM10-SPEC | DONE | ТЗ/oracle до реализации, commit e07106b |
| TGCM10-IMPLEMENT | HOST PASS | HMAC/SHA256 canonical mock receipt, no device functions |
| TGCM10-NEGATIVE | HOST PASS | 46/46, tamper/replay/context/generation/type/domain |
| TGCM10-REGRESSION | HOST PASS | 231/231 TGCM5–10+autopilot; TGCM4 recovery ASan/UBSan/Clang |
| TGCM10-BUILD | DIAGNOSTIC PASS | ESP-IDF v5.5.6 build+size; security config OFF, TGCM10 не подключён |
| TGCM10-HW | BLOCKED | Ни одного authenticated independent counter hardware доказательства |
| TGCM10-HIL | NOT RUN | Нет операций с платой, Flash/NVS/eFuse и power-cut |
| TGCM10-PRODUCTION | BLOCKED | Full tuple replay возможен при компрометации floor/nonce; trust anchor нет |

[Отчёт](docs/S3_TGCM10_VERIFICATION_20261105.md).

## NP-01-HOST — isolated transport operation owner (2026-11-05)

| ID | Статус | Критерий / факт |
| --- | --- | --- |
| NP01-BASELINE | DEVIATION RECORDED | `0aa43a3` / `lab/np00-np02-host-20261105` не обнаружены; база `6264e6e`, отдельная ветка |
| NP01-SPEC | DONE | Независимый oracle и ТЗ до реализации: `5f13e7a` |
| NP01-MODEL | HOST VERIFIED | Pure C, 8 slots, owner_id + epoch + serial, fail-closed DRAINING/QUARANTINED |
| NP01-TEST | HOST PASS | N01–N30 и S01–S03 PASS, ASan/UBSan/Clang static review |
| NP01-REGRESSION | HOST PASS | TGCM 212/212, FR01/P5, S3 autopilot 30/30; повторный post-review прогон S3 30/30 PASS |
| NP01-BUILD | DIAGNOSTIC PASS | IDF v5.5.6 build+size существующей прошивки; NP01 НЕ подключён |
| NP01-TCP/TLS-HIL | NOT RUN | Нет реальных Wi-Fi, TCP/TLS, callback quiescence и device tests |
| NP01-PRODUCTION | BLOCKED | Нет подтверждённого cleanup/transport proof и durable epoch |

[Техническое задание](experiments/np01/SPEC.md). [Отчёт](docs/NP01_HOST_VERIFICATION_20261105.md).

## NP-02-HOST — serialized transport executor evidence (2026-11-05)

| ID | Статус | Критерий / подтверждение |
| --- | --- | --- |
| NP02-BASE | DONE | От чистого NP-01 HEAD `54de687`, отдельная ветка `lab/np02-host-executor-evidence-20261105` |
| NP02-ORACLE | DONE | ТЗ и независимый E01–E32 oracle до кода: `592b7e5` |
| NP02-IMPLEMENT | HOST VERIFIED | Бounded 8 slots, точные ticket/epoch, последовательный evidence gate; код `532c058` |
| NP02-NEGATIVE | HOST PASS | E01–E32 и post-review S33–S35 PASS с ASan/UBSan/Clang; security fix `3dad5eb` |
| NP02-REGRESSION | HOST PASS | NP-01 PASS, TGCM 212/212 PASS, Autopilot 30/30 PASS дважды, в т.ч. после security review |
| NP02-BUILD | DIAGNOSTIC PASS | Xtensa cross-compile NP-02 PASS; исходный S3 build/size PASS после последовательного повторения; код NP-02 не в firmware |
| NP02-HIL | NOT RUN | Реальный HTTP, Wi-Fi, worker, TLS, cleanup и ESP32-S3 не проверялись |
| NP02-PRODUCTION | BLOCKED | Witnesses подаются симулятором; нет реального executor/queue, durable epoch или физического доказательства stop/drain |

[Отчёт](docs/NP02_HOST_VERIFICATION_20261105.md). [Oracle](experiments/np02/tests/ORACLE.md).

## NP-03 — host-only SDK handle lifetime bridge (2026-11-05)

| ID | Статус | Фактически подтверждено |
| --- | --- | --- |
| NP03-BASE | DONE | Чистый HEAD NP-02 `7828f82`; новая ветка `lab/np03-http-sdk-lifetime-host-20261105` |
| NP03-ORACLE | DONE | ТЗ и X01–X32 oracle до исходников, коммит `8591bb4` |
| NP03-IMPLEMENT | HOST MOCK VERIFIED | One-shot HTTP backend, fixed 8-ticket registry, no actual FreeRTOS task, `c8054f0` |
| NP03-NEGATIVE | HOST PASS | 30 C oracle tests + review R33–R35, ASan/UBSan/Clang; 2 deliberate close/cleanup mutations detected |
| NP03-SDK | COMPILE/LINK ONLY | Отдельная ESP-IDF v5.5.6 цель, настоящий `esp_http_client.h`, `build size` PASS; inert app_main |
| NP03-REGRESSION | HOST PASS | NP-01 PASS, NP-02 PASS, TGCM 212 tests PASS, S3 Autopilot 30/30 PASS |
| NP03-DIAG-BUILD | PASS | Отдельно существующая S3 `reconfigure build size` PASS, образ не изменён / NP-03 не подключён |
| NP03-REAL-IO/HIL | NOT RUN | Нет реальных TCP/TLS, Wi-Fi stop/drain, worker join или callbacks quiescence |
| NP03-PRODUCTION | BLOCKED | Модельный owner, нет доверенного release proof и durable epoch, целевая плата не испытывалась |

[Полный отчёт](docs/NP03_SDK_LIFETIME_HOST_VERIFICATION_20261105.md).


## NP-04 — bounded SPSC serialized owner + synthetic worker witnesses (2026-11-05)

| ID | Статус | Фактически подтверждено |
| --- | --- | --- |
| NP04-BASE | DONE | Исходный чистый NP-03 HEAD `65361f9`; ветка `lab/np04-serialized-owner-queue-20261105` |
| NP04-ORACLE | DONE | ТЗ+Q01–Q33 зафиксированы до кода, commit `bb482cb` |
| NP04-MODEL | HOST VERIFIED | C11 atomic SPSC 8 slots + sticky flags + строгий mock witness owner, commit `a8fb619` |
| NP04-REVIEW | HOST PASS | Q01–Q30 + R34–R37 + Q31 ASan/UBSan/Clang; 30 000 SPSC events + 3 повторения; 3 мутационных контроля PASS; review commit `b45a265` |
| NP04-IDF | COMPILE/LINK ONLY | Отдельный IDF v5.5.6 `build size` PASS, настоящий Xtensa объект `owner_queue.c.obj`, inert app_main |
| NP04-REGRESSION | PASS | NP-01/NP-02/NP-03 PASS; TGCM 212 tests; S3 autopilot 30/30 дважды после чистого Git |
| NP04-DIAG-BUILD | PASS | Существующая S3 `idf.py reconfigure build size` PASS; NP-04 не интегрирован |
| NP04-HIL | NOT RUN | Нет FreeRTOS worker, ISR/MPSC, реального TLS close, task-join или Wi-Fi admission barrier |
| NP04-PRODUCTION | BLOCKED | Только host-only, нет durable epoch, нет аппаратных измерений и реального drain |

[Отчёт](docs/NP04_SPSC_OWNER_QUEUE_HOST_VERIFICATION_20261105.md).


## NP-05 — isolated static FreeRTOS MPSC mailbox boundary (2026-11-05)

| ID | Статус | Критерий / фактический результат |
| --- | --- | --- |
| NP05-BASE | DONE | Чистый HEAD NP-04 `225b9c0`; ветка `lab/np05-freertos-mpsc-owner-20261105` |
| NP05-ORACLE | DONE | Контракт и M01–M36 зафиксированы до кода коммитом `9539b66` |
| NP05-IMPLEMENT | HOST MOCK VERIFIED | SDK MPSC-static-queue wrapper; serial owner NP-04 bridge; исходники `c1f5c6b` |
| NP05-HOST | PASS | M01–M32 + R37–R39, ASan/UBSan/Clang, 4 pthread×3000 events |
| NP05-NEGATIVE | PASS | 4 mutation controls обнаружили игнорирование overflow/receive failure/Wi-Fi loss/zero-wait |
| NP05-SDK | COMPILE/LINK ONLY | Отдельная ESP-IDF v5.5.6 target `reconfigure build size` exit 0, реальный `sdk_queue.c` compiled; `app_main` inert |
| NP05-REGRESSION | PASS | NP01–NP04 PASS, TGCM 212 PASS, S3 Autopilot 30/30 PASS |
| NP05-S3-BUILD | DIAGNOSTIC PASS | Неизменённая S3 `reconfigure build size` exit 0; NP05 не wired |
| NP05-HIL | NOT RUN | Нет реальных FreeRTOS задач, join, TLS stop/drain или callback quiescence |
| NP05-PRODUCTION | BLOCKED | Owner admission barrier, trusted cleanup/worker proof, durable epoch, hardware security ещё отсутствуют |

[Отчёт](docs/NP05_FREERTOS_MPSC_MAILBOX_VERIFICATION_20261105.md).


## NP-06 — safe-point worker + callback admission contract (2026-11-05)

| ID | Статус | Критерий / фактический результат |
| --- | --- | --- |
| NP06-BASE | DONE | Чистый NP-05 HEAD `e723882`, отдельная ветка `lab/np06-worker-quiescence-20261105` |
| NP06-ORACLE | DONE | SPEC + W01–W37 до кода: `e03b245` |
| NP06-MODEL | HOST VERIFIED | Atomic stop/reference gate, one-shot phases, deadline ticks; `754f1c3` |
| NP06-SECURITY | HOST PASS | W01–W33 + review R38–R42, ASan/UBSan/Clang, 3× повторение, 3 negative mutations PASS |
| NP06-SDK | COMPILE/LINK ONLY | Отдельная S3 IDF v5.5.6 target PASS; реальный `xTaskCreateStatic` исходник скомпилирован, `app_main` inert |
| NP06-REGRESSION | PASS | NP01–NP05 PASS, TGCM 212 tests PASS, S3 Autopilot 30/30 PASS |
| NP06-DIAG-BUILD | PASS | Старая S3 `idf.py reconfigure build size` PASS, NP06 не включён |
| NP06-HIL | NOT RUN | Нет рабочего RTOS execution, trusted join, callback unregister, real HTTP/TLS drain |
| NP06-PRODUCTION | BLOCKED | Нет независимой platform quiescence/worker-exit evidence, atomic Wi-Fi admission или durable epoch |

[Отчёт](docs/NP06_WORKER_LIFETIME_HOST_VERIFICATION_20261105.md).


## NP-07 — release proof ledger + SDK event unregister compile-only (2026-11-05)

| ID | Статус | Фактически проверенное |
| --- | --- | --- |
| NP07-BASE | DONE | Исходный чистый NP-06 HEAD `224e8ca`; ветка `lab/np07-resource-release-proof-20261105` |
| NP07-ORACLE | DONE | ТЗ/P01–P36 до исходников; коммит `85623e9` |
| NP07-MODEL | HOST VERIFIED | Atomic evidence ledger с отдельными close/cleanup/unregister/drain proof, интеграция fake NP-03 и NP-06; коммит `76c220f` |
| NP07-SECURITY | HOST PASS | P01–P31, review R37–R43, ASan/UBSan/Clang, три повторных host-прогона, 3 mutation controls |
| NP07-SDK | COMPILE/LINK ONLY | Реальный IDF 5.5.6 `esp_event_handler_instance_unregister` source скомпилирован отдельным Xtensa объектом; runtime barrier всегда PENDING |
| NP07-REGRESSION | PASS | NP-01..NP-06 PASS, TGCM 212/212 PASS, S3 Autopilot 30/30 PASS |
| NP07-DIAG-BUILD | PASS | Основная неизменённая S3 `reconfigure build size` PASS |
| NP07-HIL | NOT RUN | Нет реального event-loop drain, FreeRTOS join, TLS handle lifetime или аппаратной проверки |
| NP07-PRODUCTION | BLOCKED | Только синтетические release proofs; отсутствует независимый platform callback barrier и единый сетевой owner |

[Полный отчёт](docs/NP07_RESOURCE_RELEASE_PROOF_VERIFICATION_20261105.md).


## NP-08 — custom event loop with producer stop/dispatch quiescence (2026-11-05)

| ID | Статус | Фактически проверенное |
| --- | --- | --- |
| NP08-BASE | DONE | Чистый NP-07 HEAD `f9ad286`, ветка `lab/np08-private-loop-quiescence-20261105` |
| NP08-ORACLE | DONE | ТЗ и independent L01–L39 до кода: `4e56bac` |
| NP08-MODEL | HOST VERIFIED | C11 producer lease/STOP, custom SDK event loop без dedicated task, fake callback trap: `e80f1c5` |
| NP08-SECURITY | HOST PASS | L01–L34 + R40–R44 PASS, три мутации выявлены, ASan/UBSan/Clang PASS, 3 повторных финальных host-прогона |
| NP08-REVIEW-FIX | DONE | Ошибка SDK send фиксируется ДО освобождения lease; `cf7f832`, R44 PASS |
| NP08-SDK | COMPILE/LINK ONLY | ESP-IDF v5.5.6 Xtensa `reconfigure build size` PASS; `loop_owner.c.obj` реально пересобран |
| NP08-REGRESSION | PASS | NP01–NP08 PASS, TGCM 212 tests OK, S3 Autopilot 30/30 PASS |
| NP08-DIAG-BUILD | PASS | Основная S3 `reconfigure build size` PASS, NP08 не подключён |
| NP08-HIL | NOT RUN | Нет реального event loop на плате, проверки heap/stack, чужих callback и TLS |
| NP08-PRODUCTION | BLOCKED | Контрактная топология не принудительная; отсутствует platform TLS/worker proof и Wi-Fi admission gate |

[Подробный отчёт](docs/NP08_PRIVATE_LOOP_QUIESCENCE_VERIFICATION_20261105.md).


## NP-09 — HIL preflight, prepare-only, no device flash (2026-11-06)

| ID | Статус | Проверенный факт / gate |
| --- | --- | --- |
| NP09-BASE | DONE | Исходный чистый NP-08 HEAD `427daa2`; ветка `lab/np09-hil-preflight-20261106` |
| NP09-SPEC | DONE | frozen SPEC + P01–P27 oracle + HIL plan до кода, commit `4f94805` |
| NP09-MODEL | HOST VERIFIED | `np09_hil_run()` синтетический C candidate и serial transcript validator, commit `5a98a3c` |
| NP09-NEGATIVE | HOST PASS | 24 Python cases, 4 original-oracle-detected mutations, C mock success и 9 fault modes |
| NP09-COMPILE-DEFAULT | PASS / NO DEVICE | ESP-IDF 5.5.6 target `idf.py build size` PASS, `CONFIG_NP09_HIL_AUTORUN=n`, inert `app_main` |
| NP09-COMPILE-OPTIN | PASS / NO DEVICE | Отдельный build + SDKCONFIG в /tmp с `AUTORUN=y` PASS, символ `np09_hil_run` связан в ELF; НЕ прошивался |
| NP09-REGRESSION | PASS | NP-01..08 PASS, TGCM 212 OK, S3 Autopilot 30/30 PASS, исходная S3 diagnostic build PASS |
| NP09-HARDWARE | **NOT RUN** | H01–H13: нет аппаратного разрешения, serial capture, board/partition review |
| NP09-PRODUCTION | **BLOCKED** | Нет подтверждения FreeRTOS/callback quiescence, TCP/TLS worker, Wi-Fi admission, hardware security |

Ночной runner `tools/nightly_regression.py` относится к отдельному
этапу тестирования и закоммичен как `0677944`; он не входит
в коммиты реализации NP09.
[Отчёт](docs/NP09_HIL_PREFLIGHT_VERIFICATION_20261106.md).

## NP-09 — физический H01/H02 и обязательный rollback (2026-11-07)

| ID | Статус | Фактический критерий |
| --- | --- | --- |
| NP09-H01 | HIL PASS | ESP32-S3 rev0.2, 16MB Flash, security read-only, partition table/vendor verification, private factory backup SHA matches T201H |
| NP09-BUILD16 | PASS | isolated ESP-IDF 5.5.6 16MB AUTORUN=y build, 202032 B; binary hash/image/partition preflight PASS |
| NP09-H02 | HIL PASS (single loop only) | app-only write+verify; 10/10 hardware transcript; exactly one callback with expected task; stop/retire sequence |
| NP09-RESTORE | PASS | factory app 1MiB restore+verify, read-only UART diagnostic reboot, non-app 65536-byte bytewise readback |
| NP09-H03 | NOT VERIFIED | no deliberate late callback / concurrent producer after STOP |
| NP09-H04-H11 | NOT RUN | requires independent fault-injection, resource/timeout/power-cut HIL plan |
| NP09-H13 | BLOCKED | no actual HTTP/TLS and lwIP resource owner |
| NP09-PRODUCTION | BLOCKED | no real Wi-Fi admission, TLS quiescence or secured durable storage |

[Фактический hardware HIL отчёт](docs/NP09_HIL_DEVICE_VERIFICATION_20261107.md).

## NP-09/H03 — late producer post STOP / RETIRE (2026-11-07)

| ID | Статус | Подтверждённое |
| --- | --- | --- |
| NP09-H03-ORACLE | DONE | Frozen `31840e1` до C-кода |
| NP09-H03-CODE | DONE | `8c486a0`, static separate FreeRTOS task, bounded owner ACK, no production wiring |
| NP09-H03-HOST | PASS | 19 parser, 13 fault modes, 5 log mutations, ASan/UBSan/Clang |
| NP09-H03-SDK | PASS | ESP-IDF 5.5.6 16MB opt-in build; default inert build |
| NP09-H03-HIL | **BOUNDED PASS** | two late NP08 posts blocked after STOP/RETIRE, one callback, 10 frames |
| NP09-H03-RESTORE | PASS | original factory 1MiB verify, non-app 64KiB bytewise, diagnostic reboot |
| NP09-H03-REGRESSION | PASS | H02 host, NP01–NP08, TGCM212, S3 Autopilot30 |
| NP09-H03-FULL-QUIESCENCE | **NOT VERIFIED** | not an arbitrary external callback or worker join proof |
| NP09-H04-H11 | NOT RUN | concurrency, queue overflow, power-cut, OOM require independent oracle |
| NP09-H13 | BLOCKED | no lwIP/HTTP/TLS runtime |
| PRODUCTION | BLOCKED | real transport, Wi-Fi, durable state/security not integrated |

[Результаты](docs/NP09_H03_LATE_PRODUCER_VERIFICATION_20261107.md).

## NP-09/H04 — ограниченный multi-producer SMP HIL (2026-11-07)

| ID | Статус | Проверка |
| --- | --- | --- |
| H04-ORACLE | DONE | Независимые oracle перед корректировками SDK |
| H04-FAILS | DOCUMENTED | 3 ранее неуспешных device-прогона, исправлены SDK mutex wait и dispatch semantics |
| H04-HOST | PASS | 20 schema, 31 pthread schedules, 14 negative + ASan/UBSan/Clang |
| H04-REGRESSION | PASS | H02/H03/NP08, NP01–08, TGCM 212, S3 Autopilot 30/30 |
| H04-SDK-BUILD | PASS | isolated 16MB AUTORUN H04=y; default H02/H03/H04=n |
| H04-DEVICE | **BOUNDED HIL PASS** | 4 producers / 2 cores / 8 waves / 32 callbacks / 4 BLOCKED after STOP / 15 frames |
| H04-ROLLBACK | PASS | original factory 1MiB verify, non-app 65536B bytewise, UART diagnostic |
| H05–H11 | NOT RUN | held lease/callback race/overflow/OOM/load/power-cut/watchdog |
| H13 | BLOCKED | real TCP/TLS not integrated |
| PRODUCTION | BLOCKED | no real network lifecycle / secured state / end-to-end Dahua→Telegram |

[H04 device verification](docs/NP09_H04_DEVICE_VERIFICATION_20261107.md).

## NP-09/H05 — SDK-inflight STOP и phase/lease race (2026-11-07)

| ID | Статус | Проверенное |
| --- | --- | --- |
| H05-ORACLE | DONE | H05 frozen `b4a4610` до нового теста |
| H05-RACE-ORACLE | DONE | Race expected-order `79884cb` до исправления |
| H05-DEFECT | REPRODUCED HOST | Старый код допускал premature SDK unregister на fake concurrency |
| H05-FIX | HOST PASS | `07e3bec`: повторное acquire phase read после zero lease |
| H05-TEST | PASS | 11 pthread schedules, 2 mutations, deterministic race, ASan/UBSan/Clang |
| H05-REGRESSION | PASS | NP01–NP08, H02/H03/H04, TGCM 212, S3 Autopilot 30 |
| H05-SDK-COMPILE | PASS | ESP-IDF 5.5.6 default NP09/H04 control + main diagnostic |
| H05-HIL | BOUNDED HIL PASS | 2026-11-08: один прогон success-пути с real SDK witness (`call8` на хук внутри `esp_event_post_to`); W07/W12/W14 на железе NOT RUN/NOT VERIFIED; происхождение журнала NOT_ESTABLISHED. Заменяет прежнее «NOT RUN» |
| H05-VALIDATOR | PASS (форма) | Строгий валидатор, 234 случая, прежний принимал 163; hardware provenance не устанавливается |
| H05-RESTORE-APP | PASS (побайтно) | readback 1 MiB `0x0..0xFFFFF` = `pre-h05` (SHA-256 `178f4234…`), 2026-11-08 |
| H05-RESTORE-BOOT/PTABLE | PASS (побайтно) | загрузчик, таблица, NVS, `phy_init` — `ALL_REGIONS_MATCH` (readback с разрешения владельца) |
| H06–H11 | NOT RUN | callback-inflight, overflow, SDK OOM, soak, power, watchdog |
| H13 / PRODUCTION | BLOCKED | Нет реального подтверждённого TLS/HTTP owner quiescence |

[Результаты H05](docs/NP09_H05_HELD_SDK_VERIFICATION_20261107.md).

## T-202 — preflight первого read-only чтения настоящего Dahua (2026-11-08)

Ветка `lab/t202-real-dahua-preflight-20261108`. [Отчёт](docs/T202_DAHUA_REAL_READONLY_PREFLIGHT.md),
[oracle](docs/T202_REAL_DAHUA_READONLY_ORACLE.md).

| ID | Зависимости | Статус | Критерий приёмки / факт |
| --- | --- | --- | --- |
| T202-P-ORACLE | — | DONE | Oracle R01–R22, M01–M19, K01–K08, L01–L05 зафиксирован до кода (`1904856`, Amendment 1 `3dc6dec`) |
| T202-P-ENGINE | ORACLE | HOST PASS | R01–R22 под ASan/UBSan; мутанты K01/K02/K03/K07/K08 отвергнуты assert-ами oracle |
| T202-P-CLI-MOCK-TLS | ORACLE | HOST PASS | M01–M19: реальный libcurl TLS, loopback mock, pty-ввод; мутанты K04/K05/K06 отвергнуты |
| T202-P-REGRESSION | ENGINE, CLI | PASS | S3 Autopilot 33/33 (32 runner + ESP-IDF v5.5.6 build) |
| T202-L01-MODEL-FW | — | INCONCLUSIVE: 443 сейчас закрыт, 04..06.11 был открыт; модель/firmware NOT VERIFIED | Владелец читает модель/firmware/HTTPS с экрана регистратора |
| T202-L02-TLS-CHECK | L01, разрешение | BLOCKED (разрешено, но 443 закрыт; на XVR5104C-S2 нет HTTPS) | Один `--tls-check`; `T202_TLS_CHECK_OK` или класс отказа |
| T202-L03-LIVE-READ | L02, учётная запись мин. прав, разрешение | BLOCKED | Один `--allow-live`; 4 RPC; `LOGOUT=confirmed` |
| T202-L04-COUNT | L03 | NOT RUN | `RECORD_COUNT` = число учётных записей на экране |
| T202-L05-FIXTURE | L03 | NOT RUN | Обезличенная структура полей без имён/групп/session |
| T202-S3-TLS-NAME | L02 | TODO | Решить IP SAN vs `common_name` в `dahua_rpc2_https.c` |
| T202-S3-OWNER | L03, T-201 | TODO | Отдельная задача Dahua вне `app_main`, отмена по событиям Wi-Fi |
