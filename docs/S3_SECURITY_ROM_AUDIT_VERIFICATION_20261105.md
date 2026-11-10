# S3-SEC-ROM-A1 — аудит безопасности и ROM preflight
Дата: 2026-11-05 Europe/Kyiv. Документационный этап, firmware не изменён.
Base7fb1182, clean lab/s3-uart-readonly-20261105.
Ветка audit/s3-security-rom-preflight-20261105; ТЗ commit e96240a.

## 1. Подтверждённые факты
Git baseline совпал с заданием. ESP-IDF v5.5.6:
880a203ae603d08a94d06aa01e0d6761958e5e9e, SDK working tree clean.
Прочитаны актуальные root sections, TGCM4 HIL/review, UART-R1 report,
storage/HMAC/cursor/recovery/main, exact SDK eFuse table/security docs.
Исходники существуют; их compilation/mock PASS из TGCM4 не переобъявляется
новым аппаратным подтверждением.

Инструменты:
- project .venv311/bin/python: esptool/espefuse5.6.0.
- IDF Python environment: esptool4.12.0, pyserial3.5, esp-idf-size1.7.1.
- v5 команды/options с дефисами; v4 с underscore. Для подготовленного
  протокола выбран explicit project interpreter5.6.0, не ambient PATH.
- Ничего не устанавливалось и не обновлялось.

## 2. Оборудование — что реально проверено сейчас
/dev/cu.USB_SERIAL_REDACTED и парный tty существуют как character devices.
IORegistry IOSerialBSDClient подтверждает эти device paths.
lsof -nP обоих узлов: exit1, stdout/stderr пусты, пользователей порта
не обнаружено в доступном снимке. Это не гарантия отсутствия races/скрытых
handles. Serial НЕ открывался.
IOUSBHostDevice metadata: USB Single Serial, VID0x1A86/PID0x55D3
(USB bridge). Точная ancestor-связь с port/SoC не установлена этим
фильтрованным inventory; native USB Serial/JTAG не доказан.
Нельзя определять eFuse/чип/прошивку по присутствию /dev node.

Предыдущий UART-R1 (другой разрешённый сеанс, отчёт7fb1182):
2026-11-05 01:35:27–01:35:40 UTC, диагностическая S3/IDF5.5.6,
2cores/revision2, PSRAM8388608 B, но full PSRAM PASS не получен.
Две boot signatures observed; причину reset не установили.
Сегодня UART не повторялся, on-device image hash/commit не подтверждён.

## 3. Backup
Существующий файл вне repo:
~/esp/device-backups/esp32s3-full-flash-pre-lab-20261029-190525.bin.
Размер16777216, mode0600, uid501.
SHA256 повторно рассчитан потоковым чтением:
d73b6dd5a15e469a30629798664fb6e9e5c0ee30ef2679d75858d97a72b6fb15.
Совпадает с исторической записью TGCM3. Никакие байты дампа/секреты
не печатались. Это целостность старого файла, не свежий backup устройства,
не test restore и не гарантия восстановления после SB/FE/eFuse изменений.

## 4. Матрица состояния
| Механизм | Сейчас по source/config | На физическом устройстве в этом этапе |
|---|---|---|
| Secure Boot v2 | SDK поддерживает S3/RSA-PSS; CONFIG_SECURE_BOOT OFF | NOT RUN, текущее eFuse UNKNOWN |
| Flash Encryption | CONFIG_SECURE_FLASH_ENC_ENABLED OFF | enabled/release/dev UNKNOWN |
| SPI_BOOT_CRYPT_CNT | Схема3 bits/popcount изучена | NOT READ; это не DIO/QIO mode |
| eFuse key purposes/locks | SDK таблица и выборочные поля проверены offline | UNKNOWN, содержимое ключей не читалось/не печаталось |
| HMAC for NVS | existing HMAC_UP, key/purpose locks проверяются кодом | slot/key usability UNKNOWN |
| NVS encryption/token | CONFIG_NVS_ENCRYPTION OFF; fail-closed backend | actual encrypted store NOT VERIFIED |
| Partition layout | single-app: nvs24KiB, phy_init4KiB, factory1MiB; guard_sec/OTA A/B нет | Actual table NOT READ |
| USB/JTAG/ROM download | CONFIG_SECURE_ROM_DL_MODE_ENABLED=y; console UART + secondary USB/JTAG | ROM accessibility/disable bits UNKNOWN |
| Firmware rollback | bootloader rollback config OFF; factory layout | secure_version/OTA behaviour NOT RUN |
| Config/cursor rollback | Independent trusted floor/authenticated journal absent | NOT VERIFIED/BLOCKED |
| Owner enrollment | HMAC core/adapter есть; physical/entropy/coordinator absent | NOT RUN/BLOCKED |
| Pause/recovery | owner/cursor/pause gate и stopped-only record есть | Power-cut/durability/stop-drain NOT RUN |

Старый STATUS содержит ROM security-disabled observations за29октября.
Они не переснимались. Формулировки прошлых docs «OFF» не являются
доказательством сегодняшних eFuse. Source sdkconfig != installed image
!= actual eFuse, эти три слоя разделены.

## 5. Вывод по защищённому запуску Dahua Guard
Production readiness BLOCKED. Программный guard требует одновременно
SBv2 + FE RELEASE + HMAC NVS и successful prepared marker.
При нынешней sdkconfig чтение секрета отказано до NVS. Token legacy
plaintext fallback отсутствует. Нельзя «для теста» обходить эти условия.

HMAC-NVS по SDK технически работает без FE, но профиль Dahua Guard
преднамеренно строже: защита boot/code + NVS вместе. HMAC_UP derivation
не требует plaintext nvs_keys partition; derived keys есть в RAM.
Ни encryption, ни NVS CRC не дают trusted anti-rollback/AEAD состояния.
В owner-HMAC используется отдельный protected slot от NVS-HMAC.
Recovery не атомарен по трём ключам: partial/corrupt => BLOCKED; no repair.
pause record не подтверждает завершение настоящего delete RPC.
Код main diagnostic без вызовов security/network/storage; это source факт,
не точный cryptographic measurement прошивки в Flash.

## 6. Модель угроз и совместимость
| Цель | Подходящий механизм / настройка | Остаток и необратимость | Spare-board proof |
|---|---|---|---|
| Чтение/копирование Flash | Per-device XTS FE release, закрытые debug/download paths | Не абсолютная anti-clone защита; plaintext RAM/PSRAM, runtime bugs, invasive attacks; ключи/locks irreversible | ciphertext synthetic marker; другой ключ не запускает copied image |
| Подлинность boot/application | SBv2, custody signing keys, purpose/digest/revocation manifest | SB не шифрует код; signed vulnerable firmware возможно | valid signature boot, bad signature rejected |
| Неподписанная прошивка | SBv2 ROM/bootloader verification + controlled OTA | Отказ/DoS возможен; потеря signing key/всех digests может лишить recovery | negative image после отдельного Flash approval |
| Token/config secrecy | HMAC NVS + SB/FE, no logs/core dumps, RAM wipe | eFuse не защищает от разрешённого вредоносного runtime; XTS не authenticity | correct/wrong key init, dump без synthetic token, gate отказ |
| Firmware rollback | Signed app security_version + eFuse SECURE_VERSION | S3 поле16bits, ресурс конечен; старый recovery может стать недопустимым | lower version rejected, compatible recovery succeeds |
| Config rollback | authenticated state + independent trusted floor | Пока отсутствует; нельзя расходовать eFuse на каждый Telegram update | old valid NVS snapshot rejected независимым floor |
| Power loss | Consistent commits/readback + safe pause + future OTA A/B | software tests не power-cut proof; текущий factory без OTA fallback | cuts на каждой границе, no false ACK |
| Initial owner | physical verifier + unique enrollment secret + nonce + exact user/chat | Core реализован; trusted entropy/channel/coordinator отсутствуют; USB alone не owner proof | replay/foreign account/cancel/deadline/physical tests |

Копирование ciphertext на плату с другим уникальным ключом затрудняется,
но гарантировать невозможность клонирования всей системы нельзя.
HMAC/SB/FE также не исправляют Dahua HTTP MITM.
Существующая autonomous deletion цель не меняется и не активируется.

## 7. Выявленные дополнительные риски
- Read-only ROM CLI влияет на устройство: reset/ROM interrupts firmware,
  serial attach effects, sync, условные watchdog register writes.
- SB default закрывает future read-protection: FE/HMAC secret provisioning
  должен быть раньше; SB public-key digest должен оставаться readable.
- Default nvs_flash_init при HMAC config может сгенерировать/burn missing
  key. Поэтому это НЕ safe diagnostic. Наш existing-only adapter
  использует read_security_cfg_v2/secure_init, но его init может менять NVS
  maintenance metadata и тоже не выполнялся.
- HMAC_UP purpose или zero/masked readback не доказывают свободный блок.
  Secrets не раскрываем, key allocation до отдельного factory inventory.
- Всего6 key blocks: XTS256(2)+NVS-HMAC(1)+enrollment(1)+3SB digests =7.
  Такой профиль несовместим; нужно заранее выбрать реальную key/rotation
  схему, не занимать все блоки неосознанно.
- USB-OTG, USB Serial/JTAG и внешняя USB-UART bridge — разные recovery
  пути; видимость bridge не означает доступность ROM чипа.
- SOURCE/HIL protection claims из TGCM4 не повышены до production PASS.

## 8. Выполненные проверки
| Проверка | Результат |
|---|---|
| Git baseline / pinned SDK clean | PASS |
| USB nodes / filtered IORegistry | PASS metadata only |
| lsof | Нет обнаруженных holders; snapshot only |
| Backup size/permissions/SHA256 | PASS file integrity only |
| CLI version/help + installed source review | PASS offline |
| 28-field selective summary --virt --format json | PASS syntax/filter; НЕ hardware |
| Source/config/partition/storage review | DONE; gaps listed |
| Official docs | HMAC/FE/boot-selection online; SB/NVS exact v5.5.6 docs read from clean SDK when web unavailable |
| Live ROM get-security-info / eFuse summary | NOT RUN — R1 approval required |
| Real security enable/key generation/Flash/NVS/reset | NOT RUN |
| Build/unit/sanitizer regression | NOT RUN in docs-only audit; previous TGCM4 results not reused as current tests |

## 9. Подготовленные команды и следующий шаг
Полные exact commands, reset side-effects, allowed28 fields, FE release
classification, R1/R2/R3 boundaries, recovery и spare acceptance:
[ROM/HIL plan](S3_SECURITY_ROM_DIAGNOSTIC_PLAN_20261105.md).
До разрешения R1 ни одна hardware команда не выполняется.
R1 = controlled ROM entry + two serial read sessions/volatile tool effects
+ explicit normal-reset exit; R2/R3 отдельно и не подразумеваются.

## 10. Источники
Installed tool5.6.0: esptool/cmds.py get_security_info;
loader.py _connect_attempt; targets/esp32s3.py _post_connect/
disable_watchdogs; espefuse get_esp and base_operations summary filtering.
Installed SDK exact SHA: components/efuse/esp32s3/esp_efuse_table.csv;
components/bootloader_support/src/flash_encrypt.c esp_get_flash_encryption_mode;
docs/en/security/secure-boot-v2.rst (read-protection ordering);
docs/en/api-reference/storage/nvs_encryption.rst; system/ota.rst.
Online:
- https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/peripherals/hmac.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/security/flash-encryption.html
Это документация возможностей, не доказательство активации на нашей плате.

## Финальная проверка документации
PASS: ровно6 разрешённых documentation files за этап; локальные ссылки и
Markdown fences; git diff --check; ограниченный scan Telegram-token/private-key
patterns — 0 совпадений. Firmware/tools diff относительно7fb1182 пуст.
Исходники/SDK/конфигурация устройств не менялись.
