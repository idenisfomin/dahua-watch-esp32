# S3-N1B0 — результаты офлайн-проверок и security self-review

Дата: 2026-11-03. Ветка: `lab/s3-n1b-hw-posture-gate`.
Pre-code ТЗ+oracle: `docs/S3_N1B0_SECURITY_POSTURE_TECHNICAL_SPEC.md`
(commit `a52de76`).

## Реализовано

- `s3_n1b_security_gate.h/.c`: pure C11, типизированные UNKNOWN/NO/YES,
  строгий fail-closed порядок проверки **семи** предпосылок, invalid enums.
- `s3_n1b_security_gate_espidf.c`: READ-ONLY доступ к ESP-IDF status:
  Secure Boot v2, Flash Encryption release mode; неизвестное NVS key/source,
  owner identity и actual secure readback остаются UNKNOWN.
- При текущем `sdkconfig` Secure Boot, Flash Encryption и NVS Encryption
  **выключены**; SDK preflight не даёт пропуска.
- Код компилируется как IDF component, но `app_main` его не вызывает,
  новый модуль отсутствует в финальном runtime ELF (`nm`).
  Прототип C3, S3 diagnostic app и partition layout не менялись.
- `tools/s3_autopilot.py` включает новый runner в full и quick наборы;
  заданные unit expectations соответствуют новой спецификации quick mode.

## Проверки, выполненные на подключённом Mac

| Проверка | Фактический итог |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_n1b_security_gate.sh` | PASS |
| Missing/UNKNOWN/NO per every field | PASS fail closed |
| Неверные enum 0x02/0xFF | PASS invalid |
| 4096 corruptions и потеря одного evidence | PASS |
| Mock SDK compile settings ON/OFF; development/release | PASS |
| Clang ASan/UBSan + Analyzer | PASS |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | PASS, 19 tests |
| `python3 tools/s3_autopilot.py --mode offline --allow-dirty` | PASS, 20 host runners + 1 IDF build = 21 checks |
| ESP-IDF v5.5.6 `reconfigure build size` | PASS; .bin 204720 bytes |
| `git diff --check` | PASS |
| C3/main.c/sdkconfig diff | Нет изменений |
| Устройство, UART, flash/eFuse/NVS, Dahua, Telegram | NOT RUN |

Локальный machine-readable отчёт (игнорируемый, права владельца):
`build/s3-autopilot/report-20261103T063047Z-57518.json`,
21 PASS, 0 FAIL. Сборка используется исключительно как compile-only
доказательство; физическая плата и production runtime не проверялись.

Первый `python3 -m unittest` выявил 1 реальный отказ в тесте wrapper:
quick-mode теперь запускает 3 runner вместо прежних 2 и build, а
ожидалось 3 вызова. Причина подтверждена исходником `run_offline`.
Тест обновлён в соответствии с **предварительно расширенной**
функциональностью: проверяет имена всех трёх runner и build (4 вызова).
Повтор /usr/bin/python3: 19/19 PASS; ошибки не игнорировались.

## Security self-review — оставшиеся критические риски

- **P0:** bool/enum evidence в RAM не аутентифицированы.
  `ALLOW_MODEL_ONLY` не доказывает Secure Boot или NVS.
  Любой production transport обязан использовать независимый
  аппаратно/криптографически подтверждённый trust chain.
- **P0:** `CONFIG_NVS_ENCRYPTION` выключен; encrypted
  secure-store и защищённый ключ НЕ реализованы. Нельзя
  сохранять реальные секреты и объявлять N1 завершённым.
- **P0:** M1/M2B ACK ещё не интегрирован с durable N2A;
  N2 durable не проверен на Flash/отключении питания.
- **P1:** SDK probe не обнаруживает plaintext данные в legacy
  Flash; migration/rotation/scrub и factory provisioning вне этапа.
- **P1:** `esp_secure_boot_enabled`/Flash checks показаны только
  compile-only с системными headers и host shim; HIL/eFuse не
  считывались в этом сеансе. Нет доказательства anti-rollback.
- **P1:** Есть риск ложного доверия на SDK config
  без фактического verified secure storage. Поэтому при включённой
  `CONFIG_NVS_ENCRYPTION` probe возвращает UNKNOWN, а не YES.
- **P2:** Это self-review, не независимое pentest/review.

## Открытые этапы

N1B1: выбрать строго подтверждённый ESP-IDF secure-store
backend (nvs_sec_provider, per-device keys), криптографический
source-of-truth, HIL key material/partition и процедуру восстановления.
N1B2: verified commit/readback/reboot/power-cut tests без утечек
и с запретом plaintext fallback.
N2B: authenticated atomic durable journal + M2B integration.
N3–N7 остаются BLOCKED; ни auto-delete, ни production network
в S3 не включались.

**Вердикт:** N1B0 HOST/BUILD PASS. N1B/N1 и клиентский продукт — BLOCKED.
