# S3-N1B2 — отчёт офлайн-реализации модели (2026-11-03)

**Статус:** N1B2-HOST-MODEL PASS / N1B2 protected storage BLOCKED / N2B2 AEAD+durable BLOCKED / HIL NOT RUN.
**Ветка перед работой:** `docs/s3-n1b2-n2b2-spec`, базовый HEAD `e98d2cc`, рабочая директория исходно чистая.
**Среда:** подключённый Mac, ESP32-S3 ESP-IDF v5.5.6 согласно локальному SDK; физическое устройство не открывалось.

## ТЗ и архитектурное решение

ТЗ и независимый oracle были зафиксированы **до** кода в
`S3_N1B2_N2B2_TECHNICAL_SPEC.md` и
`S3_N1B2_N2B2_TEST_ORACLE.md` (HEAD e98d2cc).
Новый `S3_N1B2_N2B2_KEY_FLOOR_ADR.md` фиксирует отсутствие решения
по device-bound AEAD key, подлинному owner identity и независимому
monotonic floor. Без них переход к production envelope/commit не разрешён.

## Изменения

- `firmware/esp32s3/main/s3_n1b2_store_model.h/.c` —
  **только C11 модель**, без ESP-IDF calls, Flash/eFuse/NVS, секретов,
  аллокаций и аппаратных side effects. Проверки существующего
  N1B0 evidence, label `guard_sec`, partition subtype/size,
  key-purpose и device/owner-binding (все входные доказательства
  `TEST_FAKE`), отдельная entropy-check для будущих nonce.
- Lifecycle моделирует register-existing/read-config/init-secure/
  deregister с fail-closed классификацией отказов, обработкой
  partially acquired handle, sticky BLOCKED и отдельным CLOSED.
  При любом успешном наборе фейковых callback возвращается лишь
  `MODEL_ONLY`; функция production admission **всегда false**.
- `firmware/esp32s3/tests/host/test_n1b2_store_model.c`,
  `run_n1b2_store_model.sh` — внешне определённые негативные
  сценарии и детерминированные 10 000 повреждений полей.
- `firmware/esp32s3/main/CMakeLists.txt` — модель добавлена для
  compile-only; `main/main.c` **не изменён**, runtime не вызывает её.
- `tools/s3_autopilot.py` — новый reviewed host runner включён
  в whitelist. `tools/test_s3_autopilot.py` — единственное изменение
  существующего утверждения о числе runners: 22→23, потому что
  реально добавлен ещё один runner; ожидаемая логика тестов не ослаблена.

## Выполненные проверки

| Проверка | Результат |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_n1b2_store_model.sh` | PASS, 10 000 corruptions; 11 failure variants; ASan+UBSan; Clang Analyzer exit 0 |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | 19/19 PASS |
| `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | **24/24 PASS**, 23 host runners и одна `esp_idf_build` |
| `git diff --check` (до финального оформления отчёта) | PASS |
| Диагностический образ `dahua_guard_s3_lab.bin` в JSON отчёте | 204 720 байт |
| Wi-Fi, Dahua, Telegram, UART, Flash, NVS/eFuse, HIL | **NOT RUN** |

Фактический отчёт: `build/s3-autopilot/report-20261103T162626Z-10026.json`
(локально, в Git не включать).
В нём зафиксированы `overall=PASS`, `hardware_hil=NOT_RUN`;
`CONFIG_SECURE_BOOT`, `CONFIG_SECURE_FLASH_ENC_ENABLED`,
`CONFIG_NVS_ENCRYPTION` — false. `all_n1_to_n7_stages` остаются
BLOCKED/NOT_RUN/NOT_VERIFIED.

## Покрытие oracle и ограничения

Модель проверяет **только частичный preflight/lifecycle** из N1-01–N1-11,
N1-14–N1-16 и N1-18 на искусственных данных. Ни один fake true/bool/OK
не подтверждает свойство реального SDK или защищённого ключа.

**Не выполнены / не подтверждены:** реальный HMAC key purpose,
runtime partition subtype/size, корректный provider lifecycle в
присутствии реальных отказов SDK, подлинное происхождение owner/device,
N1-10/N1-12 аутентификация чужих encrypted records, N1-13 rotation,
N1-17 отсутствие секретов при runtime tracing, N2-01–N2-32, независимый
anti-rollback floor, durable M2B retry ledger, все H-01–H-12 сценарии.
10 000 corruptions проверяют лишь shape модели, не криптографию.

## Self-review (не независимый аудит)

- **P0 release blocker:** нет подтверждённого независимого AEAD key
  и защищённого monotonic floor; Flash-only MAC/AEAD не защищает
  от replay всей аутентичной Flash-копии.
- **P0 release blocker:** runtime authenticity/readback не реализована;
  `MODEL_ONLY` не разрешает сеть, хранение секретов или ACK.
- **P1:** существующий `s3_n1b1_secure_storage.c` пока compile-only;
  его фактические SDK resource lifetime, error/partial-register semantics
  и HIL cleanup требуют отдельного review; текущая модель не является
  доказательством этих API.
- **P1:** ещё не определены NVS-разметка/ёмкость, write amplification,
  atomic marker/floor protocol, ресурсы и устойчивость к power-cut.

## Следующий безопасный шаг

1. Согласовать root-of-trust/owner authentication, ключевой домен
   AEAD и независимый floor (либо формально изменить требование
   offline anti-rollback). Решение остаётся **OPEN**.
2. Затем отдельно подготовить N2B2 envelope/nonce/floor ADR и
   независимый crypto test oracle **до** кода, используя официальные
   контрактные API ESP-IDF v5.5.6 и известные AEAD-векторы.
3. Только после отдельного разрешения на конкретную лабораторную S3 —
   key/partition HIL, power-cut, secure readback, rotation и rollback.
   Никаких production/auto-delete изменений до приёмки.

**Итог:** частично выполнена задача N1B2-B (HOST MODEL). Не закрыты
N1B2-A/C и N2B2, не получен production security PASS.
