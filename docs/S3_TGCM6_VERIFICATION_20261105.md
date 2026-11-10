# S3-TGCM6 — офлайн-верификация factory trust / recovery floor (2026-11-05)

## Входная точка и применимые ограничения
- Вход: branch lab/s3-tgcm5-production-profile-offline-20261105, HEAD eb64a7e, рабочее дерево чистое — повторно проверено на Mac.
- Новая branch lab/s3-tgcm6-factory-floor-offline-20261105. Документационный commit 355362a (ТЗ/ADR/oracle до реализации).
- ESP-IDF v5.5.6 SHA 880a203ae603d08a94d06aa01e0d6761958e5e9e.
- Состояние устройства **не перепроверялось**: применим результат ROM R1 — SB/FE выключены, KEY_PURPOSE USER не доказывает свободного блока, SECURE_VERSION=0 на момент того чтения. TGCM4 — compile-only, TGCM5 — candidate; production остаётся BLOCKED.

## Созданные файлы и изменения
- docs/S3_TGCM6_FACTORY_TRUST_SPEC.md — ТЗ.
- docs/S3_TGCM6_FLOOR_RECOVERY_ADR.md — варианты независимого floor и сценарии recovery.
- docs/S3_TGCM6_TEST_ORACLE.md — заранее зафиксированные негативные сценарии.
- profiles/tgcm6/factory-template.json — символические key roles без физических BLOCK_KEY/ключей.
- tools/tgcm6_factory_floor_model.py — stdlib-only offline validation + mock recovery.
- tools/test_tgcm6_factory_floor.py — 53 host tests.
- Корневые README.md, ARCHITECTURE.md, DECISIONS.md, STATUS.md, TASKS.md, SECURITY_PRODUCTION_PLAN.md — статусы/риски.
- Исходники firmware, sdkconfig, TGCM1–5 tools/profile и аппаратная конфигурация **не менялись**.

## Фактически запущенные проверки

| Проверка | Команда / критерий | Результат |
| --- | --- | --- |
| Git baseline | git status --short --branch, git rev-parse --short HEAD | PASS: clean, eb64a7e до работы |
| SDK | git -C ~/esp/esp-idf-v5.5.6 rev-parse HEAD | 880a203ae603d08a94d06aa01e0d6761958e5e9e |
| TGCM6 | python3 -m unittest -v tools/test_tgcm6_factory_floor.py | PASS 53/53 |
| TGCM5 + TGCM6 + autopilot unit | python3 -m unittest -q tools/test_tgcm6_factory_floor.py tools/test_tgcm5_profile.py tools/test_s3_autopilot.py | PASS 103/103 |
| Python syntax | python3 -m py_compile tools/tgcm6_factory_floor_model.py tools/test_tgcm6_factory_floor.py | PASS |
| TGCM4 recovery/sanitizer | bash firmware/esp32s3/tests/host/run_tg_recovery.sh | PASS в пределах скрипта: TGCM4 recovery, ASan/UBSan, Clang Analyzer |
| TGCM5 output | python3 tools/tgcm5_validate_profile.py --json | structure VALID, release BLOCKED |
| TGCM6 output | python3 tools/tgcm6_factory_floor_model.py --json | template VALID, release BLOCKED, exit 0 |
| TGCM6 --require-release | python3 tools/tgcm6_factory_floor_model.py --require-release --json | exit 3, release BLOCKED; проверено ранее отдельной командой |
| ESP-IDF диагностическая сборка | export PATH=\"$HOME/esp/.idf-python311-bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin\"; . ~/esp/esp-idf-v5.5.6/export.sh; idf.py build | PASS |
| Размер диагностической сборки | idf.py size | PASS; bin 0x31fb0=204720 bytes, DIRAM 59843 bytes, memory tool reports 204601 bytes |
| Git diff | git diff --check / git diff --cached --check | PASS; проверяется перед заключительным commit |

**Граница доказательств:** build/size относится только к существующему лабораторному single-app 0x8000, без SB/FE/NVS Encryption и без TGCM6 кода в app_main. Предыдущий TGCM5 candidate partition layout не собран как production. Ни один unit-тест не использует eFuse secret/hardware.

## Негативные сценарии
- Запрет реального BLOCK_KEY assignment, device ID, ключевого digest и деклараций hardware evidence/approval/release.
- Проверка обязательных symbolic roles (один XTS128, два раздельных HMAC_UP, три SB digests), lock policy (digest readable, XTS/HMAC secret read-protected), повторяющихся/неизвестных полей.
- Невозможность подставить произвольный путь к TGCM5; fixed local path и проверка связанного TGCM5 profile.
- No floor, floor во Flash/NVS/SECURE_VERSION: STOPPED, NO_INDEPENDENT_FLOOR_MODEL.
- Старый authenticated snapshot vs mocked external floor: ROLLBACK_DETECTED_MODEL, STOPPED.
- Новый snapshot vs старый floor (power-cut between writes): UNANCHORED_FUTURE_MODEL, STOPPED.
- Равные поколения + mock auth: MODEL_MATCH, **всё равно STOPPED**.
- Заменив и snapshot, и mock floor старым валидным набором, можно снова получить MODEL_MATCH. Это намеренно протестированная модель угроз и не обещание детекции при компрометации внешнего источника.

## Self security/code review (не независимый аудит)
- Код использует Python stdlib и заранее фиксированные локальные пути, без serial/net/esptool/eFuse/write операций. Для чтения шаблона использован os.open с O_NOFOLLOW, fstat, лимитом; модель не создаёт ключей и не изменяет проекты.
- Права файлового каталога и целостность самого Python-интерпретатора не аттестованы; злоумышленник с записью в репозиторий может модифицировать сам валидатор. Он не предназначен для функции production authorization.
- Проверка подписи manifest, authenticated device inventory, root of trust, crypto channel и NVS durable storage **не реализованы**.
- Mock external floor — не реальный защищённый counter: поддельная внешняя величина или rollback самого floor обнуляет полезность сравнения.
- Результат не зависит от Telegram owner authorization, HMAC proof или факта hardware enrollment; ни один test не активирует TGCM4 network service.
- SDK NVS HMAC default init может провоцировать generation ключа, поэтому **никакой код инициализации NVS на устройстве не вызывался**.
- Дальнейший independent security review и проверки на spare ESP32-S3 требуют отдельного этапа.

## Известные блокеры
1. Отсутствие подтверждённо свободных и предназначенных для нужных ролей eFuse блоков.
2. Нужен выбор неоткатываемого, криптографически связываемого с payload источника generation/floor, совместимого с автономностью.
3. Нет factory custody/signing operations, recovery after lock, HIL power-loss/OTA и проверенной политики NVS atomics.
4. TGCM4 physical proof/onboarding coordinator, stop/drain, FR-01 TCP/TLS retirement и реальные Telegram/Dahua тесты не завершены.
5. При небезопасном Dahua HTTP в общей LAN остаётся MITM-риск; защитные флаги ESP32 не устраняют его.

## Аппаратные операции
В TGCM6 не открывались UART/USB/ROM; не выполнялись сбросы платы, команды eFuse, NVS/Flash read/write/erase, подписанная OTA, реальные ключи, токены, Dahua или Telegram. Пользовательское разрешение на ROM R1 **не** используется как разрешение R2/R3.

## Статус
**TGCM6 HOST MODEL PASS / PRODUCTION BLOCKED / HIL NOT RUN.**
Следующий технический gate: выбрать/обосновать независимый floor (или явно согласовать менее строгую модель угроз), затем проектировать проверяемый конкретный signed factory manifest и recovery/HIL consent на запасной плате. Пока нет оснований запускать security provisioning.
