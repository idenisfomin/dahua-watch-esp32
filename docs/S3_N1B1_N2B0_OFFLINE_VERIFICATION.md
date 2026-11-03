# S3-N1B1 / S3-N2B0 — результат проверки и review

Дата: 2026-11-03. Ветка `lab/s3-n1b1-n2b-offline`.
ТЗ/oracle до кода: `docs/S3_N1B1_N2B0_OFFLINE_SPEC.md`.

## N1B1 — secure-store adapter (compile-only, НЕ активен)

Новый `s3_n1b1_secure_storage.c/.h`:
- отдельный будущий NVS partition `guard_sec`, текущая partition table не изменена;
- при выключенной или неподдержанной Kconfig однозначный `ESP_ERR_NOT_SUPPORTED`;
- требует runtime Secure Boot v2 и Flash Encryption RELEASE, заранее
  подготовленный HMAC eFuse key и корректную NVS security scheme;
- использует штатные SDK `nvs_sec_provider_register_hmac`,
  `nvs_flash_read_security_cfg_v2`, `nvs_flash_secure_init_partition`,
  `nvs_sec_provider_deregister`, с очисткой временных key buffers;
- **не** вызывает `nvs_flash_generate_keys_v2`, `nvs_flash_init` без
  криптографического конфигуратора и не сохраняет plaintext секретов;
- не вызывается в `app_main` или N1A/N2A; не даёт разрешение открыть сеть.
- текущий sdkconfig: NVS encryption OFF, Secure Boot OFF, Flash Encryption OFF.
  Ветвь включённых аппаратных флагов **не испытана на устройстве**.

ПРЕДУПРЕЖДЕНИЕ: `nvs_flash_secure_init_partition` может писать NVS
в служебных целях. Вся функция предназначена только для отдельного
разрешённого HIL после provision HMAC eFuse / partitions. В этом сеансе
не вызвана и не исполняется. Полное N1B не закончено; нет owner identity,
rotation/erase, authenticated secure readback, rollback, encrypted Flash.

## N2B0 — two-slot recovery decision (чистая C11 модель)

`s3_n2b_recovery.c/.h`:
- 2 слота, schema version, owner epoch, generation, checkpoint id,
  PREPARED vs COMMITTED, внешний verifier и trusted generation floor;
- при повреждении любого присутствующего слота или невалидном tag
  возвращает BLOCKED, а не silently chooses old baseline;
- PREPARED не продвигает checkpoint; после verified committed marker
  выбирается последняя generation; тест учитывает законно существующий
  предыдущий слот; невозможные пропуски поколений отвергаются;
- commit receipt требует одновременно authenticated slot readback и
  durable commit marker readback, но bool в host — всего лишь mock.
- отсутствуют real AEAD/Flash/NVS write, фиксированный ABI-independent
  encoder M1, host mock anti-rollback source и связь M2B scheduler→N2A.
  Это **НЕ** готовая долговременная очередь: при power cut защита
  не гарантирована, пока adapter и HIL не интегрированы.

## Выполнено

- `sh firmware/esp32s3/tests/host/run_n2b_recovery.sh`: PASS,
  ASan/UBSan, 2000 коррупций, interruption/ambiguous marker,
  generation floor, epoch mismatch, static Clang Analyzer.
- `/usr/bin/python3 -m unittest discover -s tools -p 'test_s3_autopilot.py'`:
  19/19 PASS; автопрогон охватывает теперь 21 host-runner.
- `python3 tools/s3_autopilot.py --mode offline --allow-dirty`:
  21/21 host scripts PASS и ESP-IDF build PASS; 22/22.
  Локальный JSON:
  `build/s3-autopilot/report-20261103T124459Z-87058.json`.
- ESP-IDF v5.5.6 для ESP32-S3 собрал
  `dahua_guard_s3_lab.bin` 204720 bytes. N1B1 и N2B0 object files
  присутствуют, но не связаны с итоговым executable `app_main`.
- После обнаруженного edge-case (trusted floor=latest, previous alternate
  committed version) скорректирован N2B selector и повторно выполнены
  `run_n2b_recovery.sh` и Analyzer: PASS.
- `git diff --check`, C3/main.c/sdkconfig isolation: проверка перед commit.
- **Не выполнялись:** real Flash/NVS/eFuse/serial UART writes/reboot,
  тестовые Telegram/Dahua запросы с S3, AP cycling, power-cut HIL.

## Security self-review / blockers

P0: N1B1 SDK-dependent HMAC branch с включённым NVS Encryption ещё
не прошла independent production HIL, а текущая Kconfig выключена.
Нельзя делать release; проверь lifecycle default provider duplicate
registration, ключи, partition `guard_sec` и восстановление после power loss.

P0: N2B0 `verify` callback в тестах НЕ криптографический, сохраняемый
record не содержит всю M1 pending queue, atomic slot/commit marker не
проверены, trusted floor не защищён. Production N2B остаётся BLOCKED.

P0: FR-01 N3 Wi-Fi adapter до сих пор reboot-only после lifecycle stop.
Документ `docs/S3_N3_N4_N5_HIL_GATES_2026_11_03.md` описывает реальные
acceptance criteria. N3/N4/N5 нельзя назвать выполненными.

P1: ESP-IDF SDK unit build не доказывает корректной работе HMAC provider
на конкретной ревизии чипа с выделенным ключом и layout.
Нет самого HIL, теста Bluetooth/USB pairing, защиты OTA и независимого аудита.

**Вердикт:** N1B1 compile-only подготовлен; N2B0 host-model PASS;
весь N1/N2 durable/N3/N4/N5/N6/N7 — NOT COMPLETE.
