# FR-01/P4 — офлайн координация свежести и транспорта

Дата: 2026-11-03. Основа: fbd1850 (FR-01/P3), отдельная ветка
lab/fr01-p4-coordinator-offline. SDK Espressif v5.5.6, локальный
SHA 880a203a. Аппаратная цель экспериментальной сборки ESP32-S3.

## Результат (только хост)

Реализован host-only p4_coord из P3 freshness и P2 drain, с
единственным сериализованным owner. До каждого admission/tick/
completion синхронно пересчитываются deadline P3, состояние P2
и запрет открытого допуска после истечения proof lease.
Отдельный begin/probe/probe_result поддерживает *модельное*
повторное подключение без reboot, но Wi-Fi API не вызывается.

После expire/hint/link check failure P2 OPEN -> DRAINING либо
DRAINED; активные tickets не исчезают без success completion.
Ошибка cleanup => P2 BLOCKED и P3 QUARANTINED. После fatal event
P3 QUARANTINED запрещает повторное открытие, но P2 DRAINING
может выдавать ограниченные cancel intents.

Это НЕ вызов esp_wifi_connect, НЕ доступ к реальному Dahua/Telegram,
НЕ проверка настоящего TLS и НЕ разрешение открыть production gate.

## Тестирование и воспроизводимость

До реализации записаны FR01_P4_DESIGN.md и P4/tests/ORACLE.md.
Ожидаемый RED первого compile/run возник от отсутствия coordinator.c.
После реализации прошёл основной oracle. Дополнительно выполнен
mutation-test вне репозитория: удаление sync-expiry d_revoke из
временной копии coordinator.c вызвало ожидаемое падение assertion
в expiry_and_reconnect, line 37, exit 134. Это подтверждает
чувствительность конкретного теста к отсутствию механизма revoke.
Production и оригинальные тесты при инъекции не менялись.

Фактически выполнено:

1. sh experiments/fr01/p4/tests/run.sh: PASS, ASan/UBSan,
   300000 псевдослучайных переходов, негативные кейсы
   lease expiry, 8 slots, stale ticket, timeout, queue fault,
   cleanup failure, clock rollback; Clang Analyzer PASS.
2. P4_TSAN=1 sh experiments/fr01/p4/tests/run_independent.sh:
   PASS, 177155 переходов независимого ограниченного перебора
   (11 действий, глубина 5); ThreadSanitizer на двух pthread
   через mutex и 4000 операциях: PASS; Clang Analyzer PASS.
   Это не доказательство FreeRTOS safety или всех interleavings.
3. ESP-IDF experimental target:
   idf.py -DIDF_TARGET=esp32s3 reconfigure build size: PASS,
   bootloader 0x4ff0 байт, image total 194705 байт,
   .bin 194816 байт. Применялся только experimental
   compile-only target experiments/fr01/idf.
4. python3 experiments/fr01/tests/check_isolation.py: PASS,
   experimental 967 compilation units / .bin 194816,
   existing S3 976 units / .bin 204720, diagnostic
   964 units / .bin 739152; P4 символы есть лишь в
   experimental ELF. Повторная сборка production/diagnostic
   в этом проходе НЕ выполнялась.
5. Офлайн-регрессии: P1 (включая ACK-only counterexample),
   P2+TSan, P2 independent, P3+ASan/UBSan,
   P4+ASan/UBSan, P4 independent+TSan, host
   WIFI_STA_SANITIZERS=1 и WIFI_SM_SANITIZERS=1: PASS.
   Все реально запущены через Alsalibi на Mac.
6. git diff --check: PASS при проверке перед коммитом.
   Операции flash/reset, NVS/eFuse, UART, Dahua, Telegram,
   Wi-Fi/AP, Git push/merge: НЕ выполнялись.

При первой ESP-IDF попытке команда idf.py завершилась с
ошибкой окружения: cmake отсутствовал в PATH. Исправлен
только PATH, добавлением /usr/local/bin ПОСЛЕ export.sh.
Следующий запуск сборки завершился успешно; SDK не менялся.

## Security review (самопроверка, не внешний аудит)

| Приоритет | Риск | Статус P4 |
|---|---|---|
| P1 для интеграции | Срок P3 истёк, P2 продолжает admission без координации | В модели устранено: pre-admission sync+revoke; mutation RED / тест PASS |
| P1 для интеграции | Caller может передать proof_ok=true без настоящего TLS | BLOCKED: подлинность и привязка challenge к socket не реализованы |
| P1 для интеграции | Физическое отключение без доставленного event, старые prechecks | BLOCKED: silent-loss модель всё ещё допускает событие до истечения lease |
| P1 для интеграции | Внешний I/O может блокироваться, пока owner не выполняет sync | BLOCKED: нет FreeRTOS сериализации и доказанной границы времени |
| P1 для интеграции | Cancellation intent не отменяет реальные TCP/TLS/RPC | BLOCKED: нет реальных cancellation/retirement adapters |
| P2 | P2 BLOCKED после cleanup failure не позволяет получить новые cancel tickets | Учтено как fail-stop; нужен внешний аварийный cleanup contract |
| P2 | Плотный retry без backoff, если поздно интегрировать P4 | Не включать до проверенного runtime backoff; 30–35-минутный reboot budget не является SLA FR-01 |
| P2 | Поздний LOST_IP может отозвать новую валидную сессию | Fail closed, но снижение liveness и частые recovery |
| P2 | Устройство Dahua на HTTP без аутентифицированного транспорта | Отдельный риск; Telegram TLS не свидетельствует о доступности/подлинности Dahua |

P4 public API требует доверенного сериализованного владельца и
целостной RAM: никакой аппаратной защиты от произвольной записи
в exposed state struct нет. Host Boolean prechecks не проверяют
сертификат, реальное состояние Wi-Fi, привязку IP к попытке или
действительную актуальность socket. Реальный TLS success
одного endpoint не означает NETWORK_VALIDATED для Dahua.

## Критерии завершения офлайн P4

- Раздельные oracle, код, негативные тесты и independent review: PASS.
- Попытка без reboot в host модели: PASS, но отсутствуют SDK calls.
- Компиляция ESP-IDF и изоляция: PASS.
- Корреляция публичного DHCP GOT_IP с попыткой: НЕ ДОКАЗАНА.
- Реальное переподключение Wi-Fi после потери AP: NOT RUN.
- Контроль реального transport gate и завершения TCP/TLS/RPC: BLOCKED.
- Конфигурация, HIL, hardware security: NOT RUN.
- FR-01: PARTIAL, не готова к production.

Следующий безопасный этап P5: отдельно спроектировать и проверять
пределы сериализованного FreeRTOS coordinator/admission,
доставку/overflow Wi-Fi event, периодический sync owner, bounded
backoff и отключение реальных сетевых сессий при потере связи.
Реальный криптографический verifier и аппаратные испытания —
отдельные шаги с независимыми критериями и разрешением владельца.
