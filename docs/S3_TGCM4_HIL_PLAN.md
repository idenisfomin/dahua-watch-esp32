# TGCM4 — план следующего аппаратного этапа
Статус всех операций ниже: NOT RUN / BLOCKED. Этот документ не разрешение.
Сначала отдельная лабораторная S3-N16R8; никакого рабочего Dahua удаления.

## 0. Условия допуска
Зафиксировать exact board/USB serial, роль spare, ревизию, питание,
pinout/схему и вид BOOT/RST. Подтвердить физически BOOT GPIO, pull-up,
strapping и отсутствие конфликта с USB/PSRAM; не принимать старое фото
за проверку. До этого physical verifier BLOCKED, GPIO не назначается.
Снять metadata existing backups (600, размер/hash) без публикации
содержимого. Старый plaintext backup не гарантирует encrypted recovery.

До включения сети нужны законченные software dependencies: trusted
owner provisioning coordinator, canonical config hash, fresh entropy,
authenticated state/floor, stop/drain safety controller, FR-01 socket
retirement и no-reboot recovery. Их отсутствие не обходить ради HIL.
Для первого HIL можно отдельный diagnostic target без Telegram/Dahua,
который проверяет только физический input/crypto/storage.

## 1. Отдельное согласование доступа/сброса
Согласовать открытие конкретного UART/USB порта, RTS/DTR и возможность
reset. После согласия: read-only chip-id, flash-id, get-security-info,
eFuse summary без вывода ключей; проверить фактическую разметку и firmware.
Команды подготавливаются с exact port/version и режимами before/after;
даже read-only ROM probe может потребовать reset и не разрешён сейчас.
Результаты сохранять локально redacted; не публиковать hardware IDs.

## 2. Backup и восстановление ДО security changes
Отдельно согласовать ROM/read-flash с возможным reset; считать 0x000000
длиной 0x1000000 в private file, вычислить SHA256, проверить размер
16777216 и mode 600. Сверить partition table с утверждённой сборкой.
На запасной плате согласовать и проверить восстановление лабораторного
образа, readback/hash и boot. Восстановление пишет Flash, не является
частью разрешённого read-only исследования.
После encryption нужны совместимые подписанные образы/ключевая процедура;
полный старый plaintext dump НЕ план отката.

## 3. Отдельное разрешение на diagnostic flash/reboot/NVS
Показать точные file hashes, partition CSV, offsets/lengths, SDK SHA,
границы стирания каждого диапазона и команды; никаких blanket erase.
Будущий профиль включает отдельный guard_sec и OTA/recovery, но текущий
single-app CSV нельзя использовать как production. Новую разметку
рассчитать и проверить offline до согласования.
Разрешить только конкретные bootloader/table/app/data записи и reset.
Первый diagnostic image не должен auto-burn eFuse при загрузке.

## 4. Необратимый security provisioning — отдельное разрешение
Сначала подписанный manifest для каждого экземпляра:
- выделение свободных eFuse key blocks для Secure Boot digest,
  Flash XTS, NVS HMAC_UP и отдельного enrollment HMAC_UP;
- размер/алгоритм XTS, purpose каждого блока, read/write защиты,
  purpose write-lock, SPI_BOOT_CRYPT_CNT/release/download/JTAG policy;
- ключи уникальны; signing key и owner enrollment copy хранятся офлайн
  отдельно, никогда в source/args/log/chat; доступ через private files;
- точный перечень burn/read-protect/write-protect операций и необратимость;
- восстановление только подписанными совместимыми образами и проверенный
  путь обновления после блокировки debug/download.

Не назначать key IDs заранее без inventory; тестовые IDs 0/1 НЕ инструкции
для платы. Не прожигать eFuse на основании этого плана. Если recovery
невозможен, отказаться от данного профиля до отдельного решения.
После согласованного provisioning проверить read-protection/purpose,
неправильную подпись, отказ gate при неправильной схеме/partition/key.
Попытки негативного boot/Flash тоже согласовать как отдельные записи.

## 5. Owner enrollment и защищённое хранение
Только synthetic credentials сначала. Проверить физическое удержание
после normal boot, debounce, release/cancel, 120s, 3 attempts, replay
после reboot, неверный owner/private chat/config hash/device/nonce.
Проверить источник entropy и несовместимость SAR ADC/RF режимов.
Согласованно записать pause -> owner -> cursor; real token позже локально
и без echo/CLI args/environment/logs. Восстановление публикует token лишь
после exact bindings; wrong/missing record => stopped, no Telegram.

## 6. Power-cut / corruption matrix
На каждой границе nvs_set_blob/commit/close/reopen/readback отдельно для
pause/owner/cursor: отключение питания, cold boot, проверка complete-or-
BLOCKED. Не считать два успешных warm resets power-cut испытанием.
Проверить half-written record, namespace missing, wrong owner/generation,
cursor ниже initial, rollback старого валидного snapshot (ожидается BLOCKED
по независимому floor; без такого floor release НЕ проходит).
Каждый injected write/corruption имеет exact partition/range, исходную
копию и восстановление. Никаких destructive тестов на клиентской плате.

## 7. FR-01 / Telegram
Отдельный тестовый бот, отдельный token, один poller, отсутствие webhook;
не менять рабочий bot. Сначала /status synthetic, затем все семь команд.
Подтвердить TLS chain+hostname и отказ wrong CA/hostname/time; 401/429,
timeout/partial JSON/ambiguous ACK. setMyCommands — отдельное согласование.
Отключить AP/Internet/DNS, восстановить без reboot, проверить новый epoch,
закрытие старых TCP/TLS, отказ stale completions, bounded retry.
Сообщения до/после cutover и в batch не теряются преждевременным offset.
Проверить /pause на synthetic safety controller, durable stop ДО success,
restart/replay/error cursor: no resume/no skipped command.
Никаких настоящих Dahua write/delete на этом этапе.

## 8. Ресурсы и критерии
Измерить internal free/min/largest heap, peak TLS/NVS allocations,
stack high-water каждой задачи, WDT, fragmentation, reconnect stress,
PSRAM policy (секреты не помещать туда без анализа защиты), Flash wear.
Статические .su frames не являются полной глубиной вызова.
Протокол: exact artifact hash/SDK/board, операции, исходы PASS/FAIL,
redacted evidence и восстановление. FAIL не переименовывать в PASS.
До всех proof/HIL и отдельного допуска app_main Telegram и auto-delete OFF.
FR-11 остаётся автономным после однократной настройки, без Telegram
подтверждения каждого удаления; этот HIL не разрешает его активацию.
