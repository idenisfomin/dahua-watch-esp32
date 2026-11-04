# S3-TGCM3 — защищённое первоначальное подключение Telegram: ТЗ и oracle

Дата: 2026-11-04. Ветка `lab/s3-tgcm3-provisioning-preflight-20261104`.
Документ создан **до реализации**. Целевая плата ESP32-S3-N16R8;
локальный ESP-IDF v5.5.6.

## Исходные подтверждения

- `main/main.c` — диагностический, Telegram/Dahua там не работают.
- `s3_tg_secure_cursor` читает лишь существующий защищённый
  cursor, не может создавать initial cursor. TGCM2 использует
  injected owner epoch/provisioned token и не доказывает физический owner.
- `sdkconfig`: выключены Secure Boot, Flash Encryption, NVS Encryption;
  используется single-app partition table.
- Mac видит `/dev/cu.usbmodem5B900321291`; **порт не открыт**,
  reset, USB/UART HIL и Flash/NVS/eFuse write не выполнялись.
- На Mac есть сохранённая ранее 16-MiB Flash backup с private
  правами доступа; её существование не доказывает, что encrypted
  firmware можно безопасно откатить.

## Цель и границы

Спроектировать и host-test строгую **однократную** конфигурацию
Telegram owner identity, token и initial cursor, предусмотрев
долговременное хранение после hardware secure gates. Без физических
изменений, без настоящих Bot API, без записи в Git секретов.

Никакие `owner_verified=true` или `physical_present=true` в
моках не являются настоящей криптографической авторизацией. Host
модель никогда не выдаёт production admission. Реальная настройка
потребует отдельно проверенных device-bound ключей и physical
user-authenticated maintenance workflow, HIL и согласия на точные
операции с Flash/eFuse.

## Host transaction: модель

DISARMED → STAGED → CREDENTIALS_CONFIRMED →
CURSOR_CONFIRMED → HOST_READY; при любом сбое → FAULT.
Staged secret очищается при завершении/FAULT.

- owner user/chat IDs положительные, точные 53-bit целые, private
  chat; generation строго больше ранее подтверждённого, не ноль.
- Telegram bot token соответствует TGCM1 валидатору; сохранение
  в source, CLI args, env или logging запрещено.
- initial cursor в 1..9007199254740990; от независимо
  подтверждённого bootstrap, не из первого входящего update,
  не с `-1` и не из недоверенной RAM.
- Входной owner proof и физический доступ — два независимых
  внешних подтверждения; mock boolean в тестах НЕ verification.
- Сначала protected credentials write + exact readback, затем
  protected cursor seed + exact readback. Между двумя операциями
  **нет атомарной транзакции**; на частичной записи нет сети,
  owner reset/recovery должен исправить состояние.
- При исчезновении сети, неоднозначном commit или corrupt
  readback sticky FAULT без автоматического восстановления.
- Даже после HOST_READY реальная S3 app_main остаётся
  диагностической, запросов Telegram нет.

## Независимый oracle

| ID | Тест | Ожидаемое |
| --- | --- | --- |
| P01 | Нет physical/owner proof | DISARMED, callbacks не вызваны |
| P02 | Invalid token, owner IDs, generation, cursor | reject до write |
| P03 | Валидная fixture → write/readback обеих записей | HOST_READY |
| P04 | Credential write/readback fail | FAULT, cursor не тронут |
| P05 | Credential readback differs or wrong owner/gen | FAULT |
| P06 | Cursor seed/readback fail/mismatch | FAULT |
| P07 | Repeated stage, stale generation, duplicate commit | reject |
| P08 | Simulated reset между commits | DISARMED; не выдавать сеть |
| P09 | Scratch secret zeroized при success/fault | PASS |
| P10 | NVS hardware Kconfig off | No secure NVS; BLOCKED |
| P11 | Read-only USB port inventory | Presence only; HIL NOT RUN |
| P12 | ASan/UBSan + static analyzer + full offline ESP-IDF build | PASS |
| P13 | Hardware secure boot/Flash/NVS, power-cut, Telegram live | NOT RUN |

## HIL gate и recovery

До физической модификации: установить, является ли подключённая S3
запасной тестовой, проверить действующий on-device firmware, точный
USB-port, SHA256+размер backup и partition layout. Сделать recovery
план именно для будущего encrypted flash (старый plaintext backup
может быть несовместим). Затем отдельное согласие на Flash write,
reboot, NVS changes и **необратимые** eFuse/security provisioning.
Никогда не запускать эту часть по общему «продолжай».

Вначале разрешён только неинвазивный USB-инвентарь.
Проверка serial/UART может менять RTS/DTR и вызвать reboot,
поэтому отдельно не запускается. HIL Telegram — сперва
только read-only /status с фиктивными данными, никакого удаления Dahua.

Официальные документы ESP-IDF v5.5.6 NVS/Secure Boot/Flash Encryption:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/
и Telegram Bot API: https://core.telegram.org/bots/api .
