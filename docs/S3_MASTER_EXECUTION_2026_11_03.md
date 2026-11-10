# Dahua Guard ESP32-S3 — фактический прогресс по единому мастер-плану

Дата: 2026-11-03.
Ветка: `lab/s3-n1-provisioning-model`, от `c2c9279`.
Основное ТЗ: [S3_UNIFIED_MASTER_PROMPT.md](S3_UNIFIED_MASTER_PROMPT.md).

## Область текущего сеанса

- Подключён Mac `Users-MBP` через Desktop Alsalibi;
  через Remote Desktop Commander доступность основного
  мастер-промпта прочитана. Не менялись разрешения подключений.
- Read-only Git/SDK inventory: base clean, ESP-IDF v5.5.6.
  Этапы ниже ограничены OFFLINE/BUILD; никакие команды
  ESP32 Flash/erase/eFuse/reboot/UART, запись NVS, реальный
  Dahua/Telegram API и секреты не задействованы.
- Разрешение пользователя на автономную разработку относится
  к безопасной разработке/тестам. Для конкретных аппаратных,
  необратимых операций и изменения аккаунтов требуются отдельные
  условия идентификации устройства, backup, recovery и согласование.

## Подэтап N1A — защищённая политика настройки (модель)

- Oracle до кода: `d39c2fe`;
  код+тесты: `f97c1d6`.
- Набор DeviceConfig v1 без plaintext credentials, checks
  schema/generation, secret references, Dahua hostname/port,
  TLS/CA required, numeric Telegram chat.
- Window nonce/epoch/clock, ограничение auth attempts, внешний
  verifier и mock secure-store callbacks, fail closed.
- НЕТ cryptographic verifier, CSPRNG, trusted owner identity,
  protected storage, permanent anti-replay или physical GPIO.
- Результат **HOST+BUILD PASS ONLY**, whole N1 BLOCKED.
- N1B выбор протокола и secure NVS: отдельный ADR
  `S3_N1B_PROVISIONING_BACKEND_DECISION.md`, DESIGN ONLY.

## Подэтап N2A — checkpoint commit sequencing (модель)

- Oracle до кода: `6afc9c4`;
  код+тесты: `646897b`.
- M1 изменяется сначала в static scratch, затем ждёт
  внешний `persist` receipt. Неуспех/неопределённость
  оставляет live прежним и блокирует coordinator.
- Negative tests: corrupted recovered shape, wrong tokens,
  two pending alerts, mock reboot, ambiguous commit,
  sequence overflow.
- **НЕ** реализован encrypted atomic durable backend/Flash;
  M2B пока вызывает M1 ACK напрямую. Без полной
  интеграции NO production durability.
- Результат **HOST+BUILD PASS ONLY**, whole N2 BLOCKED.

## Тесты

- `sh firmware/esp32s3/tests/host/run_provisioning_policy.sh` — PASS
  (ASan/UBSan, 4000 input fuzz, Clang analyzer).
- `sh firmware/esp32s3/tests/host/run_n2_checkpoint.sh` — PASS
  (ASan/UBSan, shape/commit/reboot mock, Clang analyzer).
- 19 host runner scripts по S3/FR01 (включая T104D/T201C/T201F
  и ранее существовавшие M1/M2A/M2B/FR01) — 19 PASS, 0 FAIL.
- `idf.py -DIDF_TARGET=esp32s3 reconfigure build size` —
  PASS, `dahua_guard_s3_lab.bin` 0x31fb0 bytes (204720 B),
  total image reported 204601 bytes. Это **не HIL**.
- `nm` проверка ELF: новые N1/N2 symbols отсутствуют
  в runtime образе, поскольку app_main не использует модули.
  CMake компилирует их, но диагностический app_main
  остаётся неизменным.
- `git diff --check`, scoped file list и проверка
  отсутствия изменений C3 — PASS.
- S3 physical Wi-Fi/TLS/Dahua/Telegram, NVS persistence,
  power cut, signing/anti-rollback — NOT RUN.

## Решение об этапах N1–N7 после работы

| Этап | Реальное состояние | Следующий проверяемый gate |
| --- | --- | --- |
| N1 Secure Provisioning | N1A host модель PASS, N1B decision; real N1 BLOCKED | Owner identity, supported secure2 pairing, actual protected key store, hardware |
| N2 Durable Outbox | N2A host транзакции PASS; durable backend BLOCKED | Stable authenticated journal/atomic commit, M2B binding, power-cut HIL |
| N3 Wi-Fi Network Owner | Ранее отдельные FR01 host-модели, no-reboot recovery HIL НЕ доказан | Real socket/TLS lifetime + AP off/on HIL |
| N4 Telegram with S3 | Только Mac Telegram test confirmed; S3 NOT RUN | N1+N3, HIL one test message from S3 |
| N5 Dahua Read-only | Unverified full snapshot, no real S3 API | Model+firmware-specific read-only response and completeness |
| N6 End-to-end | Не активировано | N2+N4+N5, owner baseline, actual test account event |
| N7 Production Hardening | Не реализовано | Secure Boot, Flash/NVS encryption, OTA/rollback, independent audit/HIL |

## Отдельные P0/P1 блокеры

1. N1A callback mocks не являются криптографической
   авторизацией, физическим подтверждением владельца
   или защищённым хранилищем. Текущие S3 `sdkconfig`:
   `CONFIG_NVS_ENCRYPTION`, `CONFIG_SECURE_BOOT`,
   `CONFIG_SECURE_FLASH_ENC_ENABLED` выключены.
2. N2A не гарантирует долговечность: trusted atomic backend
   не создан, ACK M2B всё ещё может обойти checkpoint.
   Нельзя выдавать модель за сохранение при отключении питания.
3. FR01 no-reboot Wi-Fi reconnect HIL не доказан; старые
   network callbacks / TCP/TLS sessions требуют ownership.
4. Dahua parser `validated_complete=0`; реальный полный
   account snapshot не доказан. Нет доверенного E2E.
5. Production security/release NO-GO без HIL, key protection,
   signed OTA/rollback и независимого review.

## Следующий безопасный комплекс работ

N1B: подтвердить на реальной документации SDK
допустимый secured protocomm transport/identity и схему
NVS Encryption keys; начать только с offline mock-key-store
protocol, negative key/migration/power-cut tests. Затем N2B:
фиксированный ABI-independent journal encoding,
dual-slot/commit marker+authenticated integrity с crash oracle.
Интеграция в сеть, реальный S3 Telegram, Dahua и fuse-gates
допускаются только после подтверждения N1+N3 и отдельных
аппаратных условий.

Этот документ не обещает фоновую работу и не подтверждает
работоспособность аппаратного мониторинга только по Git/CI.
