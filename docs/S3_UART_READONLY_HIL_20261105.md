# S3-UART-R1 — разрешённая пассивная диагностика ESP32-S3

Дата: **2026-11-05**, интервал **01:35:27–01:35:40 UTC**
(03:35:27–03:35:40 Europe/Kyiv). Пользователь явно разрешил
открыть конкретный `/dev/cu.usbmodem[redacted]` для чтения,
предупреждён о возможности reset при открытии порта.
Разрешения на Flash/NVS/eFuse/ROM writes, reset-команды или
Dahua/Telegram не давалось.

## Исходное состояние и конфигурация

- На Mac `Users-MBP` подключён USB serial device
  `/dev/cu.usbmodem[redacted]`, характерное устройство.
  `lsof` не обнаружил других пользователей порта до открытия.
- Базовая ветка `lab/s3-tgcm4-owner-recovery-20261104`,
  HEAD `9cd616b`, working tree clean. Для протокола создана
  ветка `lab/s3-uart-readonly-20261105`.
- Исходный S3 `firmware/esp32s3/main/main.c` содержит
  PSRAM diagnostic без активного Telegram/Dahua.
  `firmware/esp32s3/sdkconfig` указывает console UART 115200.
- Python из ESP-IDF environment + `pyserial 3.5`;
  создан `serial.Serial(port=None, baudrate=115200,
  timeout=0.4, write_timeout=0, exclusive=True,
  rtscts=False, dsrdtr=False, xonxoff=False)`.
  Перед `open()` выставлены `dtr=False` и `rts=False`.
  Никаких serial writes, transmit bytes или ESP reset commands.
  После 12-секундного receive порт закрыт успешно.
- Вывод фильтровался по фиксированному белому списку
  диагностических строк и маркеров T104; необработанный
  UART dump в Git, чат или backup не сохранялся.

## Результат фактического UART-сеанса

- `PORT_OPEN_OK` и `PORT_CLOSED` без исключений.
- Принято **4609 байт**, **88 строк**.
  Среди них 2 boot/reset signature, 19 диагностических строк;
  66 неизвестных строк умышленно не показаны.
  Количество необработанных строк НЕ свидетельствует об их
  безошибочности: они не исследовались.
- Безопасно отобранный вывод:
  - `Dahua Guard S3: PSRAM diagnostic (volatile RAM only)`
  - `ESP-IDF: v5.5.6`
  - `CPU cores: 2, chip revision: 2`
  - `PSRAM initialized: yes`
  - `PSRAM available by API: 8388608 bytes`
  - `Internal 8-bit heap: 402380 total / 384880 free /
    384880 minimum / 319488 largest bytes`
  - `Registered PSRAM heap: 8388608 total / 8386156 free /
    8386156 minimum / 8257536 largest bytes`
  - наблюдались `T104C_START`, `T104C_BASELINE`,
    4× `T104C_SMALL_PASS`, 4× `T104C_HEAP`,
    `T104C_BULK_ALLOCATED`, `T104C_PATTERN_PASS`
    (частичный вывод, **не финальный результат** всех циклов).
- В 12-секундном фрагменте **не наблюдалось** подтверждённых
  `T104C_RESULT PASS` / `T104D_RESULT PASS` либо
  достаточной доказательной информации о завершении испытаний.
  Не заявлять полного T104C/D PASS на основании этих данных.
  Более ранние отдельные HIL-прогоны T104C с итоговым PASS
  зафиксированы в STATUS.md/TASKS.md; **они не были повторно
  подтверждены этим 12-секундным UART-сеансом**.
- Boot signatures увидены в период сеанса.
  Причина не установлена: возможно сам сброс при USB/serial
  open или отдельное событие загрузки. Несмотря на заданные
  `dtr=False/rts=False`, **нельзя утверждать, что reset
  не происходил**. Намеренно reset-команд не отправляли.
- Текст диагностики на плате совпадает по форме с S3
  `main.c`, но **точное совпадение on-device бинарника с
  конкретным Git commit не проверено** (нет readback/hash).
  Видимый firmware — диагностический, поэтому этот HIL не
  доказывает работу Telegram, Dahua, encrypted NVS или автоудаления.

## Границы проверки и последствия

| Действие | Статус |
| --- | --- |
| Присутствие USB serial на Mac | PASS |
| Пассивное открытие + получение UART | PASS |
| Число CPU / chip revision / PSRAM init и размер | Подтверждены отчётом UART |
| Частичные T104C малые аллокации и pattern pass | Наблюдались, не полный HIL |
| Полная T104C/T104D итоговая проверка | NOT CONFIRMED |
| Отсутствие reboot | NOT CONFIRMED; boot signatures observed |
| ROM probe / get-security-info / eFuse summary | NOT RUN |
| Измерение TLS/Telegram/Dahua/FR-01 | NOT RUN |
| Firmware Flash, NVS write/erase, eFuse, security enable | NOT RUN |
| Перезапуск устройства отдельной командой | NOT RUN |

## Следующие безопасные шаги

1. Не делать повторного открытия UART только ради
   `T104C_RESULT`: открытие может вызвать новый reset.
2. Прежде чем проводить ROM read-only security probe
   (`get-security-info`, chip/flash ID) — отдельно согласовать
   возможность перевода платы в bootloader и reset, так как
   это новое device-affecting действие.
3. Для аппаратного owner-proof/Flash Encryption/NVS security
   нужна отдельная запасная лабораторная ESP32-S3, проверенный
   recovery plan и отдельное разрешение на любые записи/eFuse.
4. Сохранять статус Telegram/автоудаления как NOT RUN/BLOCKED.
   Зафиксировать фактическое поведение RTS/DTR и цикл загрузки
   лишь при дальнейшем разрешённом HIL.

Это приложение — протокол одного разрешённого сеанса UART.
Доказательств «полной безопасности», «готовности к эксплуатации»
или «успешной прошивки» он не содержит.
