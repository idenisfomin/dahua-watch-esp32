# S3-TGCM10 — отчёт о host-only witness receipt model (2026-11-05)

## Вход
- Реально проверено на Mac: ветка `lab/s3-tgcm7-9-offline-gates-20261105`, HEAD `d204f2d`, clean. Новая ветка `lab/s3-tgcm10-receipt-contract-offline-20261105`.
- ESP32-S3, ESP-IDF `v5.5.6`, SHA `880a203ae603d08a94d06aa01e0d6761958e5e9e`.
- Текущая прошивка диагностическая single-app, SB/FE/NVS Encryption в sdkconfig выключены.
- Документы `docs/S3_TGCM10_RECEIPT_CONTRACT_SPEC.md` и `docs/S3_TGCM10_RECEIPT_TEST_ORACLE.md` зафиксированы **до кода** в commit `e07106b`.
- Источники фактов: официальные документы ESP-IDF v5.5 (OTA anti-rollback) и Microchip ATECC608B-TNGTLS Counter/Configuration Zone, ссылки в ТЗ.

## Реализация
- `tools/tgcm10_mock_receipt.py`: только Python stdlib (`hashlib`, `hmac`, `struct`, `re`, `dataclasses`). `make_mock_receipt` — синтетический issuer с test-only HMAC key; `verify_model` — сверка canonical bytes, SHA-256, context, generation и MAC.
- `tools/test_tgcm10_mock_receipt.py`: негативные и положительные проверки, включая RFC4231 HMAC-SHA256 test vector, неверный домен, session replay, неверный тип и длину.
- Отдельная архитектура модели, без линковки с ESP-IDF firmware и без назначения hardware witness/counter.

## Запущенные проверки
| Действие | Результат |
| --- | --- |
| `python3 -m unittest -v tools/test_tgcm10_mock_receipt.py` | 46/46 PASS |
| `python3 -m unittest -q tools/test_tgcm5_profile.py tools/test_tgcm6_factory_floor.py tools/test_tgcm7_floor_decision.py tools/test_tgcm8_factory_preflight.py tools/test_tgcm9_power_cut_model.py tools/test_tgcm10_mock_receipt.py tools/test_s3_autopilot.py` | 231/231 PASS |
| `python3 -m py_compile tools/tgcm10_mock_receipt.py tools/test_tgcm10_mock_receipt.py` | PASS |
| `bash firmware/esp32s3/tests/host/run_tg_recovery.sh` | PASS, включая TGCM4 ASan/UBSan/Clang Analyzer |
| `idf.py build` после ESP-IDF v5.5.6 `export.sh` | PASS, только существующая диагностическая прошивка |
| `idf.py size` | PASS: бинарный размер 0x31fb0=204720 B; `Total image size` по size tool 204601 B; DIRAM 59843 B |
| `git diff --check` / `git diff --cached --check` | Выполнить перед commit |
| `git status --short --branch` | Проверить после commit |

Не запускались: hardware bench/HIL, serial/ROM, firmware flash/reset, eFuse/NVS/Flash read/write, OTA, Telegram/Dahua, сетевые испытания, физическое отключение питания, production crypto provisioning. Флаги SB/FE/NVS Encryption НЕ активированы.

## Самопроверка security (не независимый аудит)
- Отсутствуют реальные секреты. В unit-тестах ключи выводятся из явных синтетических строк, непригодных для защиты реального продукта. Ни одной команды работы с устройством.
- Digest и MAC проверяются constant-time `hmac.compare_digest`; входные размеры ограничены; у HMAC есть domain separation и длины ID, чтобы избежать неоднозначного разбиения сообщения. Схема не считается production ABI.
- Проверены подмена snapshot/device/witness/challenge, replay нового session challenge, изменения поколений, неверный MAC/key. Они возвращают отказ; при MODEL_MATCH всё равно STOPPED/NO_POLL/NO_DELETE/NO_ACK/RELEASE_BLOCKED.
- **Критический остаточный риск:** HMAC не доказывает, что mock issuer использует **независимый монотонный** источник. Старый полный tuple (state, receipt, floor, challenge) может дать MODEL_MATCH; повтор receipt в той же сессии тоже. Counter ATECC608B-TNGTLS не привязан к ключам, а его чтение по локальному I2C без защищённого протокола может быть подменено. Нет достоверного source provenance/nonce generation/cache после reboot или atomic counter+state binding. Нельзя использовать эту модель как secure unlock.
- Нет key custody, энтропии, проверенного TLS/Dahua protocol, owner provisioning, реального stop/drain, FR-01 отмены TCP/TLS, NVS atomic write, factory manifest/hardware HIL. Никакой code-path к firmware нет.

## Технический статус
**TGCM10 OFFLINE MODEL TEST PASS / DIAGNOSTIC BUILD PASS / PRODUCTION BLOCKED / HIL NOT RUN.**

Следующая внешняя зависимость — выбор конкретного поддерживаемого защищённого источника монотонного состояния с доказуемой проверкой происхождения, защищённой и согласованной операцией binding receipt->state, ресурсом записи и сценарием восстановления после аварийного питания. Без этого безопасная функция auto-resume и destructive Dahua FR-11 не активируется.
