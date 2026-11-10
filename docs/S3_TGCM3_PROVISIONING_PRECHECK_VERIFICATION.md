# S3-TGCM3 — проверка подготовки защищённой настройки

Дата: 2026-11-04. Ветка `lab/s3-tgcm3-provisioning-preflight-20261104`.
Базовый HEAD `7d5f847`, doc-first ТЗ `f0e1ee4`.

## Факты и изменения

- Добавлен чистый host/compile-only транзакционный
  `s3_tg_bootstrap_model.[ch]`. Два независимых mock-подтверждения
  owner/physical presence, строгий bounded token/user/chat/generation/
  initial cursor. После записи credentials требуется точный readback,
  затем запись cursor и отдельный readback.
  При любом отказе token staging стирается, состояние sticky FAULT.
  При повторной stage или отсутствии required callback — тоже
  sticky FAULT; добавлены соответствующие негативные тесты.
  `s3_tg_boot_production_admitted()` **всегда false**.
- Добавлен compile-only SDK secure store
  `s3_tg_secure_owner_store.[ch]`: `guard_sec/tg_owner/bundle`,
  versioned blob, one-shot new record, strict encrypted NVS
  preflight, NVS commit/close/reopen/readback, zeroize buffer.
  Existing/corrupt record не перезаписывается даже owner из теста.
  После review введено требование нулевого хвоста token buffer:
  иначе запись полного `char[128]` могла сохранить посторонние
  байты RAM после NUL. Добавлен негативный тест перед записью.
- TGCM2 cursor расширен `s3_tg_secure_cursor_seed_once()`:
  однократная начальная запись; существующая запись не
  стирается, не перезаписывается, не откатывается; при
  сбое или несоответствии readback блокирует продолжение.
- Нет механизма independent owner cryptographic proof или trusted
  physical presence, нет первичного Telegram-verified update ID.
  Реальные provisioning и HIL **не включены**.
- `app_main` не вызывает новые модули; ни Telegram, ни Dahua,
  ни Flash/eFuse/NVS реальные изменения не происходили.

## Выполненные проверки — подтверждённые

| Проверка | Статус |
| --- | --- |
| `sh firmware/esp32s3/tests/host/run_tg_bootstrap.sh` | PASS: P01–P10 synthetic, отдельный negative Kconfig OFF, ASan/UBSan, Clang Analyzer |
| `/usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py` | 19/19 PASS |
| `/usr/bin/python3 tools/s3_autopilot.py --mode offline --allow-dirty` | **PASS 30/30** (29 host runners + IDF v5.5.6 build), итоговый JSON `build/s3-autopilot/report-20261104T182956Z-77850.json` |
| Static SDK compile-only | Новый NVS storage + cursor seed являются объектами S3 build; не используются из app_main |
| USB existence read-only | PASS: два character devices `/dev/cu.USB_SERIAL_REDACTED`, `/dev/tty.USB_SERIAL_REDACTED`; serial не открывался |
| Backup metadata | PASS: прежний private owner-only backup 16,777,216 bytes, `-rw-------`, вне репозитория |
| Backup SHA-256 | `d73b6dd5a15e469a30629798664fb6e9e5c0ee30ef2679d75858d97a72b6fb15` (хэш существующего файла, не проверка восстановления) |
| Real device UART/reset, firmware, power-cut, Secure Boot/NVS/eFuse, Telegram/Dahua | **NOT RUN** |

## Обнаруженные ограничения и риски

**P0 — Hardware root-of-trust unavailable.** Реальный S3 sdkconfig:
Secure Boot OFF, Flash Encryption OFF, NVS Encryption OFF,
single app layout. Вызываемый storage API в этом состоянии
должен вернуть ESP_ERR_NOT_SUPPORTED **до обращения к NVS**,
что проверено на host mocks и compile-only; не тестировалось
на железе. Нет HMAC eFuse key initialization/verification.

**P0 — Owner authentication not implemented.** Модель
`simulated_owner_authenticated=true` и
`simulated_physical_presence=true` — это тестовые предположения.
Нельзя допускать эти флаги как hardware proof. Никаких реальных
доверенных owner ID/token/initial cursor в устройстве ещё нет.

**P0 — Two-key commit is not atomic.** Credentials и cursor
пишутся раздельно. Power loss после успешной записи credentials
может заблокировать повторную первоначальную настройку,
поскольку overwrite намеренно запрещён. Нужна независимо
аутентифицированная процедура восстановления/ротации и
аппаратные power-cut испытания до release. Нельзя считать
успешный nvs_commit защитой от rollback.

**P0 — Unknown device role and active firmware.** Видимость
USB character device не подтверждает, что это именно наша
ESP32-S3, её текущую прошивку, работоспособность UART,
bootloader, сетевой контроллер или мониторинг. Открытие serial
может вызвать reset. До проверки на отдельной лабораторной плате
и явного разрешения на reset/flash аппаратную часть не трогали.

**P0 — Telegram initial cursor.** Получение последнего
подтверждённого ID должно быть согласовано с owner и реальным
Bot API; не делать `getUpdates(offset=-1)` и не принимать первый
входящий update как подтверждение личности владельца.
Токен и ID не вводились и не собирались.

**P1 — Resource/cancellation.** Не проверены heap/stack при
NVS ciphertext/TLS, PSRAM placement, Wi-Fi recovery и отзыв
сокетов. Плата в реальной сети и Telegram не тестировалась.

## Следующая безопасная граница

Отдельно подтвердить: подключённый USB — запасная/тестовая
ESP32-S3, а не работающий security monitor; согласовать
контролируемое открытие UART (возможен reboot), точные
Flash writes и аппаратные security provisioning операции.
**Никакого eFuse/Secure Boot/Flash Encryption включения до
выполнения recovery плана на отдельной плате и нового
явного разрешения**.

Нельзя заявлять, что созданный адаптер уже защищает реальные
секреты пользователя: он существует лишь в коде, который
в текущем образе S3 не активирован.

## Дополнительный code review / USB metadata

- Проверка `ioreg -r -c IOSerialBSDClient -l -w0` показала
  `IOTTYDevice=USB_SERIAL_REDACTED` и соответствующие callout/
  dial-in paths, но не доказывает тип платы или действующий firmware.
  Открытия serial, DTR/RTS и reset не выполнялось.
- Review выявил две локальные ошибки границ: повторная попытка stage
  во время pending ранее не вызывала sticky FAULT; отсутствующие
  callback ранее не уничтожали staged token. Исправлены с сохранением
  негативных тестов.
- Защита от неканонического хвоста token buffer: `owner_store`
  отклоняет ненулевые байты после завершения строки до обращения к NVS,
  чтобы не копировать случайный RAM в persist blob.
- Известное незакрытое ограничение: host callbacks сами не доказывают
  криптографическую аутентичность владельца, physical presence,
  monotonic anti-rollback, Flash durability или power-cut recovery.
  Этап НЕ считается production-ready.
