# TGCM9 — завершение офлайн-модели и регрессия на Mac (2026-11-05)

## Проверенная исходная точка
- Исходная ветка `lab/s3-tgcm7-9-offline-gates-20261105`, HEAD `33cca01`, исходный рабочий каталог содержал только неотслеживаемый `tools/tgcm9_power_cut_model.py`; файла тестов не было.
- Перед изменениями прочитаны навыки Dahua Guard Dev (project-inspection, espidf-development, security-review) и реальные AGENTS.md / профиль sdkconfig / docs/S3_TGCM9_POWER_CUT_ORACLE.md.
- SDK: `~/esp/esp-idf-v5.5.6`, commit `880a203ae603d08a94d06aa01e0d6761958e5e9e`; target `esp32s3`.
- Текущий `sdkconfig`: single-app, Secure Boot/Flash Encryption/NVS Encryption выключены. ROM/eFuse заново не измерялись.

## Что изменено
- `tools/tgcm9_power_cut_model.py` — синтетическая модель транзакции, созданная в предыдущем ходе; в этот раз проверена на Mac и исправлены проверки некорректного состояния.
- `tools/test_tgcm9_power_cut_model.py` — перенесены тесты TGCM9, добавлены две проверки ранее обнаруженных дефектов.
- `docs/S3_TGCM9_MAC_VERIFICATION_20261105.md` — этот отчёт.
- `README.md`, `DECISIONS.md`, `STATUS.md`, `TASKS.md` — краткий статус.
- Прошивка, разделы Flash, `sdkconfig`, плагины, Git remotes, исходники TGCM4–TGCM8 не изменялись.

## Дефекты, обнаруженные при самостоятельной проверке
1. `recovery(SyntheticState(None, 5))` выбрасывал `TypeError` вместо контролируемого `INVALID_INPUT`. Исправлено проверкой типа/range обязательного committed generation.
2. `recovery(SyntheticState(5, 5, pending_durable=True))` возвращал `MODEL_MATCH` при отсутствии `pending_generation`. Исправлено: `INVALID_INPUT`.
3. Оба примера добавлены как регрессионные проверки; имеющиеся тесты не ослаблялись.

## Фактически выполненные команды и результат
- `python3 -m unittest -v tools/test_tgcm9_power_cut_model.py`: **32/32 PASS** на Mac.
- `python3 -m unittest -q tools/test_tgcm5_profile.py tools/test_tgcm6_factory_floor.py tools/test_tgcm7_floor_decision.py tools/test_tgcm8_factory_preflight.py tools/test_tgcm9_power_cut_model.py tools/test_s3_autopilot.py`: **185/185 PASS**.
- `python3 tools/tgcm9_power_cut_model.py --json`: **168** synthetic cases, **0** policy invariant violations, `release=BLOCKED`. Отдельные результаты: AUTH_FAILURE_MODEL=42, FLOOR_DIVERGENCE_MODEL=6, FLOOR_UNAVAILABLE_MODEL=21, MODEL_MATCH=8, PENDING_UNRESOLVED_MODEL=6, ROLLBACK_DETECTED_MODEL=1, STOP_NOT_DURABLE=84.
- `python3 tools/tgcm9_power_cut_model.py --require-release --json`: exit **3**, `release=BLOCKED`.
- `python3 -m py_compile tools/tgcm9_power_cut_model.py tools/test_tgcm9_power_cut_model.py`: PASS.
- `bash firmware/esp32s3/tests/host/run_tg_recovery.sh`: PASS, включая строки `TGCM4_ASAN_UBSAN_CLANG_ANALYZER_PASS`.
- В каталоге `firmware/esp32s3`, после `export PATH="$HOME/esp/.idf-python311-bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"` и `. "$HOME/esp/esp-idf-v5.5.6/export.sh"`: `idf.py build` PASS; `idf.py size` PASS; DIRAM 59843 байта, image size according to size tool 204601 байт. Это **только** диагностическая single-app сборка (TGCM9 не линкуется в firmware), не подписанный OTA, не HIL.
- `git diff --check` и `git diff --cached --check` — перед фиксацией; `git status` — после фиксации.

## Security review — пределы проверенного
- Модель оперирует только синтетическими числами и булевыми предположениями о подлинности, без API записи NVS/eFuse, serial, сети, ключей и реальных идентификаторов.
- `MODEL_MATCH` **не** подтверждает криптографическую подлинность и независимость floor: замена и Flash-снимка, и floor на старую согласованную пару даёт тот же результат.
- `STOPPED/NO_POLL/NO_DELETE/NO_ACK/BLOCKED` — лишь возвращаемый host-model policy, без реального stop/drain, Telegram worker или Dahua интеграции.
- Факт успешной сборки **не** подтверждает поведение при реальном power cut. Нужны аппаратный источник свежести, защита от подмены/повтора, атомарное хранилище, протокол привязки identity и payload, HIL на запасном устройстве и отдельное согласование.
- Текущие защитные флаги ESP32 выключены. Ни Secure Boot, ни Flash Encryption, ни NVS Encryption не включались.

## Аппаратные/внешние операции
Не выполнялись ROM/serial/eFuse/Flash/NVS/USB/reset, OTA, сообщения Telegram, Dahua RPC/write/delete и GitHub push/merge. Работа ограничена файлами и host tests на Mac.

**Результат: TGCM9 HOST PASS; BUILD DIAGNOSTIC PASS; PRODUCTION BLOCKED; HIL NOT RUN.**
