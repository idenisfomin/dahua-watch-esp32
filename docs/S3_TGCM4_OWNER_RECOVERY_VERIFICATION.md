# S3-TGCM4 — фактическая офлайн-проверка
Дата: 2026-11-04. Base 2a561de; ветка lab/s3-tgcm4-owner-recovery-20261104.
Doc-first commit 808a73a. Hardware / live Telegram NOT RUN.
Offline scope реализован; production admission BLOCKED.

## Факты
На подключённом Mac проверены Git clean baseline, обязательные документы,
TGCM1–3 исходники/тесты, текущая sdkconfig/partition CSV и SDK sources.
ESP-IDF v5.5.6, SHA 880a203ae603d08a94d06aa01e0d6761958e5e9e, SDK clean.
Security flags OFF, single-app nvs/phy_init/factory, guard_sec отсутствует.
app_main/main.c и sdkconfig.defaults не изменены.
USB character device присутствует; serial не открывался.
Существующий S3 backup: 16777216 bytes, mode600, вне repo;
в этом этапе проверены metadata, не содержимое/восстановление/hash.

## Реализация
- s3_tg_owner_auth: 112-byte domain-separated HMAC transcript, one-shot,
  3 attempts/120s, expiry/cancel/clock rollback/overflow, wipe.
- s3_tg_owner_auth_espidf: existing protected HMAC_UP key only, отдельный
  от NVS key, runtime gate, no key generation. Target compile-only.
- s3_n1b1_secure_storage: protected key checks, revoke-before-init,
  deinit перед secure init для устранения SDK already-initialized shortcut;
  successful lifecycle marker required by TGCM cursor/owner gate.
- s3_tg_recovery: stopped-only owner/gen-bound pause запись, idempotent
  commit/reopen/readback; full owner+cursor+pause validation before token
  publication, no repair writes, zero output on failure.
- s3_tg_owner_service_espidf: повторные hardware gate checks,
  gate lost after prepare => no fetch/send/pause/commit.
- Existing TGCM1–3 wire formats и component architecture сохранены.

Никакого реального физического verifier, entropy/onboarding coordinator,
trusted floor, authenticated state journal, real stop/drain или production
network owner не создано. Входные proofs/nonce/binding требуют внешнего
доверенного источника. Нельзя подключать сервис к app_main.
HMAC подтверждает знание per-device secret, а не сам Telegram account:
нужен separately authenticated private sender и локально одобренная pair.

## Воспроизводимые результаты
| Проверка | Реальный результат |
|---|---|
| sh firmware/esp32s3/tests/host/run_tg_recovery.sh | PASS |
| Auth RFC4231 + 112 transcript/32 tag corruption positions | PASS (host CommonCrypto, не hardware HMAC) |
| Replay/cancel/expiry/3-attempt/clock/physical revoke/crypto failure | PASS |
| Pause/owner/cursor partial, missing, mismatch, corrupted record, initial cursor floor | PASS |
| set-before-error/ambiguous commit/readback failure | PASS synthetic NVS |
| /pause worker -> actual pause adapter -> mocked NVS -> reply -> cursor | PASS; no false success/offset on error |
| Hardware gate OFF / secure-init marker absent | PASS, zero NVS I/O, output zero |
| Runtime hardware gate loss after prepare | PASS, no Telegram callbacks |
| TGCM2/TGCM3 standalone regressions | PASS, ASan/UBSan/Clang |
| /usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py | PASS 19/19 |
| /usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty | PASS 31/31 (30 reviewed host runners + IDF build) |
| python3 tools/tgcm4_target_compile.py | PASS 5 Xtensa TUs, security-ON branch compile without config mutation |
| idf.py size | PASS, measurements below |
| Separate security review | Completed self-review; not external audit |
| Real ESP32, eFuse, Flash/NVS modifications, Telegram/Dahua | NOT RUN |

Первый full report: build/s3-autopilot/report-20261104T185447Z-82186.json.
После дополнительных pause integration/replay tests финальный:
build/s3-autopilot/report-20261104T185725Z-84026.json:
overall PASS, 31/31, hardware_hil NOT_RUN.
Autopilot JSON фиксирует base docs HEAD и dirty=true, поскольку запуск
выполнен до итогового commit; это не тест ранее committed TGCM3.
Коммит документации не меняет tested C source.

Первый локальный compile выявил missing return у переименованного test main;
исправлен. Python allowlist test выявил 30 vs старое29; обновлены точный
count и проверка нового reviewed runner. Без отключения safety assertions.

## Ресурсы
Diagnostic bin 204720 B, image 204601 B, factory 1MiB, 80% free.
DIRAM 59843/341760 B; Flash code86102/data44600 B.
Новые модули не вызываются main и вырезаются linker GC: размеры
диагностической прошивки НЕ бюджет будущего Telegram runtime.
Native host sizeof(auth)=136, recovered=176, pause blob=40 B.
Xtensa GCC -fstack-usage security-ON: recover208, pause_read/save96,
auth_begin/verify64, HMAC adapter32, secure init112 B собственных frames.
Не включены stack callees NVS/HMAC/TLS, scheduler/interrupt frames;
runtime heap/PSRAM/stack high-water NOT RUN. В ядрах нет malloc;
SDK provider/NVS имеют allocations и возвращают ошибки.

## Незакрытые ограничения
P0 physical proof/entropy/config-hash coordinator; actual key installation;
authenticated mutable state + independent rollback floor; initial Telegram
cutover source; no-reboot FR-01 and socket retirement; real safety stop/drain.
NVS XTS не AEAD. Partial provisioning => BLOCKED с локальной reauthorization,
не автоматическое восстановление/erase. Zero/default stopped — запрет
policy, не доказательство завершения in-flight real deletion.
Подробности: S3_TGCM4_SECURITY_REVIEW.md и S3_TGCM4_HIL_PLAN.md.
Цель FR-11 сохранена: автономное удаление после однократной безопасной
настройки; Telegram не должен подтверждать каждое удаление.

## Запреты соблюдены
Не было flash/reset/erase, serial open, eFuse, реальных NVS writes,
Wi-Fi/Dahua/Telegram API, рабочих токенов, bot menu, auto-delete.
NVS вызовы выполнялись только в host mocks; SDK лишь компилировался.
Push/merge не выполнялись. Future HIL требует отдельного согласия
на конкретные операции из HIL plan.

## Изменённые файлы

- ARCHITECTURE.md
- DECISIONS.md
- README.md
- SECURITY_PRODUCTION_PLAN.md
- STATUS.md
- TASKS.md
- docs/S3_TGCM4_HIL_PLAN.md
- docs/S3_TGCM4_OWNER_RECOVERY_SPEC.md
- docs/S3_TGCM4_OWNER_RECOVERY_VERIFICATION.md
- docs/S3_TGCM4_SECURITY_REVIEW.md
- docs/S3_TGCM4_TEST_ORACLE.md
- firmware/esp32s3/main/CMakeLists.txt
- firmware/esp32s3/main/s3_n1b1_secure_storage.c
- firmware/esp32s3/main/s3_n1b1_secure_storage.h
- firmware/esp32s3/main/s3_tg_owner_auth.c
- firmware/esp32s3/main/s3_tg_owner_auth.h
- firmware/esp32s3/main/s3_tg_owner_auth_espidf.c
- firmware/esp32s3/main/s3_tg_owner_service_espidf.c
- firmware/esp32s3/main/s3_tg_recovery.c
- firmware/esp32s3/main/s3_tg_recovery.h
- firmware/esp32s3/main/s3_tg_secure_cursor.c
- firmware/esp32s3/tests/host/run_tg_recovery.sh
- firmware/esp32s3/tests/host/test_tg_owner_auth.c
- firmware/esp32s3/tests/host/test_tg_owner_service.c
- firmware/esp32s3/tests/host/test_tg_protected_init.c
- firmware/esp32s3/tests/host/test_tg_provision_storage.c
- firmware/esp32s3/tests/host/test_tg_recovery.c
- firmware/esp32s3/tests/host/test_tg_secure_cursor.c
- firmware/esp32s3/tests/host/tg_secure_stubs/esp_efuse.h
- firmware/esp32s3/tests/host/tg_secure_stubs/esp_hmac.h
- firmware/esp32s3/tests/host/tg_secure_stubs/nvs_flash.h
- firmware/esp32s3/tests/host/tg_secure_stubs/nvs_sec_provider.h
- tools/s3_autopilot.py
- tools/test_s3_autopilot.py
- tools/tgcm4_target_compile.py

## Финальные проверки Git/секретов
Scoped scan: 35 изменённых текстовых файлов, 0 совпадений
типовых действительных Telegram token/private key форматов; тестовые
fixture явно FAKE_ONLY/MOCK_ONLY, crypto key публичный synthetic.
Это ограниченный scan, не гарантия отсутствия секретов любого формата.
