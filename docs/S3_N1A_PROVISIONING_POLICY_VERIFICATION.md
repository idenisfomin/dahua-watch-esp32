# S3-N1A — фактическая host-модель provisioning, отчёт

Дата: 2026-11-03.
Ветка: lab/s3-n1-provisioning-model.
ТЗ/oracle до кода: d39c2fe.
Среда: macOS, SDK ESP-IDF v5.5.6, esp32s3.

## Создано

- `main/s3_provisioning_policy.{c,h}` — **модель**, single owner C11,
  no malloc/no I/O/no NVS/no Flash/no secrets.
- `tests/host/test_provisioning_policy.c` и
  `tests/host/run_provisioning_policy.sh` с ASan+UBSan и Clang analyzer.
- Исходный `app_main` НЕ изменён. Код модели только компилируется
  отдельным CMake source, но ещё не вызывается runtime.

## Доказанные свойства только в host-модели

- Проверка device ID, 16-byte externally supplied nonce, session epoch,
  window до 120000 ms, clock regression/overflow.
- Синтетический verifier callback по имени `verify` проверяет
  test fixture; он **не является криптографией**.
  Реальные proofs не проверялись ни на Mac, ни на ESP32.
- Ограничение 3 неудачных попыток -> FAULT.
- Validated Config schema=1 и generation=current+1,
  непустые bounded credential references, Dahua hostname/port,
  52-bit Telegram numeric chat ID и обязательный TLS/CA режим.
  Это НЕ хранит Wi-Fi/Dahua/Telegram секреты.
- В модели success после secure_write/mock_readback
  устанавливает MODEL ACTIVE. Это **не** доказательство
  encrypted store или N3 network admission.
- Любая ошибка callbacks -> DEGRADED, отсутствие success flag.
- Всё mutable состояние, включая previous epoch, в RAM;
  после перезагрузки anti-replay пока не является durable.

## Выполненные проверки

| Команда/проверка | Результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_provisioning_policy.sh` | PASS |
| Unit negative, TTL, stale epoch, clock rollback, config schema, auth limit | PASS, host |
| 4000 malformed config fuzz variants | PASS, host |
| ASan/UBSan, Clang analyzer | PASS |
| 14 host regression scripts S3/FR01 | 14 PASS, 0 FAIL |
| ESP-IDF v5.5.6 `idf.py -DIDF_TARGET=esp32s3 reconfigure build size` | PASS |
| Размер S3 `.bin` | 0x31fb0 bytes = 204720 bytes; image output 204601 bytes |
| Real pairing/physical presence / key attestation / encrypted NVS | NOT IMPLEMENTED, NOT RUN |
| ESP32-S3 HIL, Wi-Fi, Telegram, Dahua | NOT RUN |
| Secure Boot, Flash Encryption, NVS Encryption | sdkconfig: NOT ENABLED |

## Раздельный security/code self-review

- **P0:** bool `physical_gate_hint` не является подлинным
  физическим подтверждением владельца; требуется hardware
  adapter с проверкой GPIO/корпуса.
- **P0:** callback `s3_prov_verify_fn` позволяет подставить
  заведомо разрешающий mock. Ни один такой callback нельзя
  подключать к production. В будущем — поддерживаемый
  Espressif secure provisioning protocol (напр. SRP6a/AES-GCM
  security2 при подтверждённом использовании), owner-confirmed
  identity, защищённые ключи и отдельная проверка.
- **P0:** `secure_write` и `secure_readback` только
  иллюстрируют границу доверия; bool не доказывает шифрование,
  атомарность и восстановление после power cut.
- **P0:** все nonce/epoch/state RAM-only, reboot позволяет
  потерять счётчик anti-replay. Не включать вне host-модели.
- **P1:** Dahua host по умолчанию TLS-only; реальный тестовый
  XVR может не поддерживать HTTPS. HTTP исключение — отдельный
  документированный риск, не отключение проверки из кода.
- **P1:** maintenance из MODEL ACTIVE не доказывает отозванный
  network owner; обязательный N3 cancellation/retirement.
- **P2:** ограничение numeric Telegram chat до 52 бит и ASCII
  host/references может отклонять нестандартные валидные
  конфигурации. Безопасная ошибка вместо подстановки.
- **P2:** ни авторизация, ни secure persistent migration,
  ни wipe реальных SDK heap copies не проверены.

Это **self-review**, не независимый внешний аудит.
Status: N1A HOST/BUILD PASS; N1 complete = BLOCKED.
Документация по реальным требованиям:
docs/S3_UNIFIED_MASTER_PROMPT.md и
docs/T301_SECURE_PROVISIONING_GATE.md.
