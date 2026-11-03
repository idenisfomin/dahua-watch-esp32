# Dahua Guard S3 — лабораторная прошивка

Этапы T104-A/B подтверждены для лабораторной S3, но вся T-104 остаётся IN_PROGRESS. [План PSRAM, памяти/стека и OTA-разделов](../../docs/T104_PSRAM_MEMORY_OTA_PLAN.md).

Статус: независимый минимальный проект ESP-IDF. **Не является** реализацией Dahua/Telegram.

## Среда
- Цель: ESP32-S3-N16R8; реальная Flash обнаружена esptool как 16 МБ.
- Зафиксированный SDK: ESP-IDF **v5.5.6**, официальный git tag.
- SDK и toolchain устанавливаются отдельно от Git-репозитория в `~/esp/esp-idf-v5.5.6` и `~/.espressif`.
- В ветке `codex/t104-a-psram` PSRAM включена: Octal, 40 МГц, `MALLOC_CAP_SPIRAM`, boot memtest. На реальной плате 2026-10-29 инициализация 8 МиБ и встроенный тест подтверждены дважды. Отдельные стресс-тесты ещё не выполнены.

## Сборка на macOS (без прошивки)

```bash
# Mac использовал Python 3.11; подготовленная локальная PATH-обёртка:
export PATH="$HOME/esp/.idf-python311-bin:$PATH"
cd ~/Projects/dahua-watch-esp32/firmware/esp32s3
. ~/esp/esp-idf-v5.5.6/export.sh
idf.py set-target esp32s3
idf.py build
idf.py size
```

Фиксированный SDK: tag `v5.5.6`, SHA
`880a203ae603d08a94d06aa01e0d6761958e5e9e`.
В этой конкретной среде `~/esp/.idf-python311-bin/python3` указывает
на `/usr/local/bin/python3.11`. На другом компьютере следует отдельно
настроить Python версии, поддерживаемой ESP-IDF; глобальные Python/Git
настройки менять не обязательно.

Исходная сборка T-101 2026-10-29 **прошла**, бинарник составлял 192288 байт.
Сборка T104-A/B из `b0acdd7` — **199088 байт**, `idf.py size` успешно создал отчёт. При повторении
сборки версия приложения/время компиляции могут измениться; побитовая
воспроизводимость не проверялась.

`idf.py build` **не** прошивает устройство, не меняет Flash/eFuse и не устанавливает секретов.
В показанной выше последовательности команд прошивка не выполняется; фактические HIL-испытания, отдельно разрешённые владельцем, перечислены ниже.
Файл `sdkconfig` и каталог `build/` локальные и игнорируются Git.

## Что проверяет программа при запуске
- Версию ESP-IDF, ядра и ревизию ESP32-S3.
- Размеры доступных heap-пулов internal RAM и зарегистрированной PSRAM.
- Никаких GPIO-изменений, сетевых соединений, NVS, Dahua RPC или Telegram.

**Не проверяет:** исправность всех ячеек PSRAM, безопасную загрузку, TLS, OTA,
восстановление после сбоя питания и работу самого Dahua Guard.

## Результат HIL этапа T-101 до включения PSRAM, 2026-10-29
По отдельному разрешению владельца сохранён полный 16-МБ дамп Flash в
`~/esp/device-backups/` с правами владельца 600, вне репозитория. Не копировать
этот файл или журналы в Git: он может содержать секреты; дополнительного
шифрования дампа пока нет.

`idf.py -p /dev/cu.wchusbserial5B900321291 -b 115200 flash` — успешно.
Образ приложения дополнительно прошёл `esptool verify-flash`.
После двух аппаратных сбросов получен диагностический вывод ESP-IDF v5.5.6,
dual-core, heap 405812 total / 388200 free байт, PSRAM 0 (поскольку выключена
в sdkconfig), без panic в захваченном выводе. Secure Boot и Flash Encryption
остались выключены по `get-security-info`. Детали и ограничения: STATUS.md.

## Результат T104-A/B, 2026-10-29

- Согласованная лабораторная прошивка `b0acdd7`, `199088` байт, `ESP-IDF v5.5.6` успешно записана на S3. После прошивки проверен digest приложения через `esptool verify-flash`.
- Встроенный startup memtest `SPI SRAM memory test OK`; два отдельных UART-reset/запуска выявили **8 МиБ Octal PSRAM @40 МГц**; `esp_psram_is_initialized()` true, `esp_psram_get_size()` — `8388608`.
- Зарегистрированный PSRAM heap total 8388608 / free 8386156 / largest 8257536 байт; internal free 384880 байт. Panic в захваченном выводе не обнаружен.
- Резервные образы сохранены локально, вне Git (полный старый 16-МБ дамп и свежий снимок 256-КБ адресов изменяемых областей). Security/eFuse не изменялись. Слияние/push не выполнялись.
- Это **не** отдельный тест полного объёма PSRAM с шаблонами, не тест длительной стабильности и не работающая система Dahua.
- Подробнее: `STATUS.md` и план T-104.


## T104-C — аппаратное испытание PSRAM (DONE)

В отдельной ветке `lab/t104-c-psram-patterns` подготовлены 6 паттернов,
7 × 1 МиБ одновременно и 3 цикла проверки. Все тесты вне устройства:
`firmware/esp32s3/tests/host/run.sh`; [план и границы](../../docs/T104C_PSRAM_TEST_PLAN.md).
Сборка `idf.py build` и `idf.py size` успешны, `.bin` = 201728 байт. По отдельному разрешению на тестовую S3 записано **только приложение** коммита `1c8eed0`, `verify-flash` PASS. Два аппаратных HIL-прогона (второй после RTS-reset): каждый 7 МиБ одновременно, 18 PASS-шаблонов, 140206080 сравнений и 0 несовпадений, heap восстановлен. [Фактический протокол](../../docs/T104C_PSRAM_TEST_PLAN.md). Холодный старт, длительные испытания и нагрузки Wi-Fi/TLS не проверены.


## T104-D1 — internal heap / stack (HIL DONE)

Отдельная ветка `lab/t104-d-internal-heap`: после успешного теста T104-C
профилируются внутренний heap, фрагментация 24 блоков и watermark
основной задачи; используется `heap_caps_check_integrity`.
Модельные позитивные и негативные сценарии:
`firmware/esp32s3/tests/host/run_t104d.sh`.
Host-тесты (6 сценариев) PASS, статический анализ 0 diagnostics, сборка ESP-IDF v5.5.6 и size PASS, образ 204720 байт. После отдельного разрешения прошито только приложение `e352dea`; `verify-flash` PASS, два HIL-прогона (с RTS-reset) завершились `T104D_RESULT PASS`. Каждый прогон: три раунда фрагментации; internal heap 384880 → min 335632 → 384880 байт; largest free block 319488 → 319488 байт; минимум свободного стека 1840 байт. Сетевой этап D2 не выполнен.
[План](../../docs/T104D_INTERNAL_HEAP_PLAN.md).


## T201/T202 — read-only фундамент (без аппаратной прошивки)

Ветка `lab/t201-t202-readonly-foundation`: добавлены строгая валидация
синтетического ответа `userManager.getUserInfoAll` и политика Wi-Fi retry.
Host-тесты: `tests/host/run_snapshot.sh`,
`tests/host/run_wifi_retry.sh`. Компоненты не активируют сеть; реальный
Dahua RPC, Telegram, secure provisioning и auto-delete отсутствуют.
[План/ограничения](../../docs/T201_T202_READONLY_FOUNDATION.md).


## T-202 — MD5 Default challenge-response (офлайн)

Изолированный `dahua_default_auth.c/.h` вычисляет H2 UPPERCASE
через Mbed TLS. Синтетические host-тесты:
`tests/host/run_default_auth.sh`.
**Не подключается к Dahua**, не хранит секреты, не выполняет login
и не вызывается из `app_main`. [Контракт и риски](../../docs/T202_RPC2_LOGIN_CONTRACT.md).


## T-202 — RPC2 read-only + HTTPS (не включено в app_main)

`dahua_rpc2_client.c` выполняет challenge/login/read users/logout
с внедряемым транспортом и жёстким отказом при неполном ответе;
`dahua_rpc2_https.c` — отдельный HTTPS-only адаптер с CA.
Парсер всё ещё возвращает `validated_complete=0`.
Host-тесты `tests/host/run_rpc2.sh` и
`tests/host/run_https_adapter.sh`. Реальный Wi-Fi/Dahua,
хранение секретов, HIL и auto-delete отсутствуют.
[Отчёт](../../docs/T202_READONLY_RPC2_OFFLINE.md).


## T-201 — Wi-Fi offline state machine

`wifi_link_state.c/h` — автономный C11 автомат состояний,
**не** включён в `app_main` и не запускает Wi-Fi.
Тесты с fault injection и ASan/UBSan:
`tests/host/run_wifi_link_state.sh`.
Сетевая интеграция, secure provisioning и HIL — открыты.
[План и ограничения](../../docs/T201_WIFI_OFFLINE_STATE.md).


## T-201-B — RAM-only ESP-IDF STA service (не запущен)

wifi_sta_service.c/h: ESP-IDF v5.5.6 Wi-Fi driver, интерфейс
для будущего защищённого provisioning, очередь событий,
single-owner pump, потеря IP/сессии и аварийная очистка.
Не вызывается из app_main. Synthetic host/mocks:
tests/host/run_wifi_sta_service.sh
(флаг WIFI_STA_SANITIZERS=1). Дальнейшие ограничения:
[Wi-Fi adapter](../../docs/T201B_STA_DRIVER_OFFLINE.md),
[provisioning gate](../../docs/T301_SECURE_PROVISIONING_GATE.md).


## T-201-C — офлайн fault-injection lifecycle STA

Host runner: tests/host/run_t201c.sh,
опционально T201C_SANITIZERS=1. Проверены
start/stop, DHCP и отложенные события.
Известный непроверенный аппаратно ABA/stale GOT_IP
воспроизведён на host; блокер не исправлен.
Документ: docs/T201C_STA_LIFECYCLE_FAULTS.md.
Wi-Fi не запускается из app_main.


## T-201-D — временная блокировка повторного STA сеанса

После исследования SDK выбран fail-closed вариант C: один lifecycle и один
connect за boot. Stop и срок второй попытки оставляют FAULTED; автоматического
reconnect/reboot нет. Backoff/DHCP автомат сохранён, но безопасное восстановление
и production activation BLOCKED. Офлайн ASan/UBSan, регрессии, analyzer и
IDF build прошли. [Отчёт](../../docs/T201D_STA_EVENT_CORRELATION.md).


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
[Исследование и HIL-план](../../docs/T201E_STA_SAFE_RECONNECT.md),
[самопроверка code/security](../../docs/T201E_STA_SAFE_RECONNECT_REVIEW.md).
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
[Отчёт](../../docs/T201F_STA_EVENT_BARRIER_PROTOTYPE.md),
[самопроверка](../../docs/T201F_STA_EVENT_BARRIER_REVIEW.md).

## S3-M1 — transactional account alert model (offline, 2026-11-03)

Добавлен `main/s3_account_monitor.c/h` — чистый C11 single-owner
контракт для будущих уведомлений: обнаруживает изменения только
между двумя независимо подтверждёнными **полными** snapshot,
хранит pending события до verified ACK и только тогда коммитит
baseline. Нет SDK network I/O, секретов, flash storage, удаления
аккаунтов или вызова из app_main. Текущий parser не может доказать
полноту ответа (validated_complete=0); real Dahua, Wi-Fi, Telegram
и secure provisioning **не интегрированы**.

Host/ASan/UBSan tests: `sh tests/host/run_account_monitor.sh`
(1024 independently enumerated scenarios, 2432 mock alerts).
Specification: ../../docs/S3_ACCOUNT_MONITOR_STAGE1_SPEC.md.
Evidence/review: ../../docs/S3_ACCOUNT_MONITOR_STAGE1_VERIFICATION.md.

## S3-M2A — Telegram ACK/HTTPS adapter (offline, 2026-11-03)

`main/s3_telegram_delivery.{c,h}` формирует bounded UTF-8 JSON
и проверяет Bot API `ok=true`/Message/chat ID. Только verified
ответ позволяет вызвать S3-M1 ACK; отказ оставляет pending.
`main/s3_telegram_https.{c,h}` компилируется с pinned ESP-IDF,
использует `esp_crt_bundle_attach`, проверку hostname и HTTP POST,
запрещает redirects; DEBUG SDK logging запрещено compile guard,
поскольку request path включает token.
Сборка успешно проходит, но `app_main` не вызывает adapter.
**Это не действующий Telegram-бот и не S3 monitoring firmware.**

Проверки: `sh tests/host/run_telegram_m2a.sh` (моки ESP HTTP,
ASan/UBSan, 4000 malformed cases, clang analyzer, unsafe DEBUG
compile rejection). Подробности: docs/S3_M2A_TELEGRAM_VERIFICATION.md.

## S3-M2B-1 — bounded retry over M1 pending (offline, 2026-11-03)

`main/s3_alert_outbox.{c,h}` — чистая C11 single-owner модель,
НЕ отдельная копия очереди. Уже существующие 128 M1 pending
сохраняются до verified Telegram ACK. Backoff 1/2/4/8/16/32/60s,
после 8 failures — EXHAUSTED (без удаления события).
Unique ticket+M1 token и обособленный revoke/retire предотвращают
ложный ACK при late callback. Никаких sockets, Wi-Fi/Telegram/NVS
и интеграции в app_main, **power-loss persistence отсутствует**.

Host проверки: `sh tests/host/run_alert_outbox.sh` (65 536
independent model patterns, ASan/UBSan, Clang Analyzer).
ТЗ: ../../docs/S3_M2B1_RAM_OUTBOX_SPEC.md.
Отчёт: ../../docs/S3_M2B1_RAM_OUTBOX_VERIFICATION.md.

## Roadmap N1–N7: утверждённый порядок дальнейшей разработки

- **[Единый мастер-промпт S3 N1–N7 с полным планом и чек-листом](../../docs/S3_UNIFIED_MASTER_PROMPT.md)** — основной документ для продолжения.
- [7 этапов, зависимости и приёмочные ворота](../../docs/S3_SEVEN_STAGE_EXECUTION_PLAN.md).
- [Чек-лист реализации первых четырёх этапов](../../docs/S3_STAGES_1_4_IMPLEMENTATION_GUIDE.md).
- [Детальный чек-лист N5–N7](../../docs/S3_STAGES_5_7_IMPLEMENTATION_GUIDE.md).

Первое сообщение тестового Telegram-бота подтверждено **с Mac**, а не
с ESP32-S3. Никакой protected provisioning, durable outbox, реальный
Wi-Fi recovery или Dahua/Telegram HIL из-за создания этих документов
не активируется.

## N1A/N2A — безопасная offline-разработка (2026-11-03)

- `main/s3_provisioning_policy.{c,h}`: *модель* авторизованной
  настройки и проверка несекретной схемы, не реальная криптография.
- `main/s3_n2_checkpoint.{c,h}`: copy-on-write M1 state + внешний
  checkpoint receipt до RAM publish, **не** durable Flash storage.
- Host проверка: `sh tests/host/run_provisioning_policy.sh`,
  `sh tests/host/run_n2_checkpoint.sh` (ASan/UBSan/Clang).

**Не активировано в app_main.** SDK NVS/Flash/Secure Boot
защита не включена. Никаких секретов и новых сетевых вызовов.
До HIL и проверки cryptography/storage/network-owner production
monitoring запрещён.

ТЗ и evidence:
- ../../docs/S3_N1A_PROVISIONING_POLICY_SPEC.md
- ../../docs/S3_N1A_PROVISIONING_POLICY_VERIFICATION.md
- ../../docs/S3_N1B_PROVISIONING_BACKEND_DECISION.md
- ../../docs/S3_N2A_CHECKPOINT_TRANSACTION_SPEC.md
- ../../docs/S3_N2A_CHECKPOINT_TRANSACTION_VERIFICATION.md
