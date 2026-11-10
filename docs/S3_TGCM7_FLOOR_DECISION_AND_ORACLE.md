# TGCM7 — архитектурный gate независимого floor (ТЗ + oracle до кода)

Дата: 2026-11-05. Исходная точка TGCM6 commit 740304e. Статус: **OFFLINE ONLY / ADR OPEN / RELEASE BLOCKED**.

## Факты и источники
- Текущий ESP32-S3 ESP-IDF v5.5.6, single-app, Secure Boot/Flash Encryption/NVS Encryption OFF. Реальное состояние платы не измерялось на TGCM7.
- SECURE_VERSION в ESP-IDF относится к версии firmware и не является частым монотонным счётчиком Telegram owner/cursor/pause.
- ATECC608B имеет два monotonic counters; для варианта TNGTLS документирует верхнее значение 2,097,151, потенциальный скачок более чем на 1 при отключении питания и отсутствие привязки counter к ключам. **Нельзя автоматически утверждать cryptographic freshness по одному Counter-read.**
- Никакой интерфейс к ATECC608B/SE050 не реализован и не проверен на плате; варианты не выбраны и не закуплены.

Источники:
https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/ota.html
https://www.microchip.com/en-us/product/ATECC608B
https://onlinedocs.microchip.com/oxy/GUID-59F7F830-64CA-4EE1-A21D-C5745DEC9509-en-US-2/GUID-EABA157C-F433-421D-ADC3-EC4B495E96FB.html

## Цель
Только host-only модель предварительного выбора trust architecture. Не создавать SDK driver, NVS, криптографический ключ или provisioning. Не выдавать «подтверждённый secure element». Разделить 4 варианта: Flash-local (недостаточен), firmware eFuse (не тот тип версии), внешний элемент (перспективен, но не проверен), сервер (зависит от сети и меняет требования).

## Политика (инварианты)
- Для любого входа production=BLOCKED и network=DISABLED. Даже гипотетически успешный набор свойств максимум MODEL_ELIGIBLE.
- DATA floor не хранится во Flash/NVS или SECURE_VERSION, должен быть независимым, с подтверждённым provenance и authenticated binding с generation/record hash/identity.
- Наличие счётчика в компоненте **не** доказывает защиту I2C/связывание с snapshot. Неподтверждённые authenticated read/writes — BLOCKED.
- Недоступность счётчика/сети, ошибки аутентификации, rollback, generation discrepancy, исчерпание лимита, counter jump после power cut — STOPPED.
- Предельный ресурс счётчика по конкретной модификации нужен из product datasheet. Модель должна проверять budget и при отсутствии точной спецификации отказывать.
- Неизвестные поля и типы входа отвергать, никаких внешних путей/подключений.
- Никакой network/device/Flash/eFuse action. Статический кандидат — только input для обсуждения.

## Oracle TGCM7
| ID | Synthetic condition | Ожидание |
|---|---|---|
| F7-01 | Flash/NVS-local floor | REJECT_UNTRUSTED_SOURCE / BLOCKED |
| F7-02 | SECURE_VERSION как data floor | REJECT_FIRMWARE_ONLY / BLOCKED |
| F7-03 | External counter без authenticated binding | REJECT_UNBOUND_COUNTER / BLOCKED |
| F7-04 | External counter, *модельные* provenance + binding, доступность | MODEL_ELIGIBLE / BLOCKED |
| F7-05 | Server receipt без сети | REJECT_OFFLINE_DEPENDENCY / BLOCKED |
| F7-06 | Counter at maximum / unknown budget | REJECT_WEAR_BUDGET / BLOCKED |
| F7-07 | Counter jump, snapshot/floor mismatch, replay | REJECT_COUNTER_DIVERGENCE / BLOCKED |
| F7-08 | Wrong type, unknown field, fake release request | INVALID_INPUT / BLOCKED |
| F7-09 | Candidate JSON without real provisioning | CANDIDATE_VALID / BLOCKED |
| F7-10 | --require-release | nonzero / BLOCKED |

## Приёмка
Независимые тесты отрицательных примеров, код не вызывает hardware/net, общий TGCM5/TGCM6 тестовый набор не регрессирует. ADR остаётся OPEN; модель не является proof of secure counter.
