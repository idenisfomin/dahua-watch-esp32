# FR-01/P6 — аппаратная проверка периодического Network Owner

Дата: 2026-11-03. Ветка: `lab/fr01-p6-hil-metrics`.
Исходная база: `d52ab15`, ТЗ/oracle: `319460c`, реализация:
`850e88c`. Этап автономного HIL с обязательным возвратом factory.

## Разрешение и безопасный объём

Владелец разрешил прошивку для текущего экспериментального этапа.
На подключённой S3 выполнены кратковременная замена **только**
factory app-раздела и возврат исходного приложения. Это прерывает
все штатные функции мониторинга на время эксперимента.
В экспериментальном firmware нет явных вызовов esp_wifi,
esp_netif, TCP, HTTP, TLS, RPC, Telegram, NVS или esp_restart.
NVS, eFuse, ключи, bootloader и partition table не были целями
записи; `erase-flash` и штатный `idf.py flash` не применялись.

## Предварительная идентификация

- Реальный chip: ESP32-S3 (QFN56), rev v0.2, USB-UART.
- `get-security-info` от esptool v5.6.0:
  Secure Boot Disabled; Flash Encryption Disabled;
  `SPI_BOOT_CRYPT_CNT=0x0`.
- Backup `flash_full_16m.bin` (16 777 216 bytes) SHA-256
  совпал с записанным в T201H отчёте. `factory_backup.bin`
  (1 048 576 bytes), SHA-256
  `900b4254cb5947cad7727648f4fd8e63d1c73f062ad1fea214e053e72f19fc2f`
  совпал с историческим отчётом.
- Перед HIL: live `verify-flash 0x10000 factory_backup.bin`
  и `verify-flash 0x8000 partition_table.bin` PASS (digest matched).
- Сгенерированная таблица разделов длиной 3072 bytes совпала с
  первыми 3072 bytes 4096-byte backup. Остальной backup — 0xFF.
  Layout: NVS 0x9000/24KiB, PHY 0xf000/4KiB,
  factory 0x10000/1MiB.
- Mac на AC, USB port свободен.

## Программные проверки (PASS)

- P6 host `run.sh`: ASan/UBSan, 250/251ms, tickets, cleanup,
  timeout, overflow; Clang Analyzer PASS.
- P6 `run_task_mock.sh`: instrumentation oracle:
  wake counter, max 100/250/251ms, minimum 3000/2500 bytes,
  faults sticky; task creation/duplicate/failure PASS.
- P6 `run_independent.sh`: 4500 variants / 13500 checks PASS.
- FR01 P1–P5 host regressions PASS; independent `clang --analyze`
  для task_adapter.c PASS.
- ESP-IDF v5.5.6: isolated HIL
  `idf.py -DIDF_TARGET=esp32s3 reconfigure build size` PASS,
  image size 197025 bytes, binary 197136 bytes.
  HIL .bin SHA-256:
  `5764c118cbe3886833fef2daa1b07b522338b79b2e0705cbd5813e2200047a0c`.
- Прежний FR01 compile-only image пересобран: bin 198608 bytes,
  isolation PASS. Production and diagnostic old build artifacts
  inspected (не пересобирались): 204720 / 739152 bytes.

## Реальный HIL: ESP32-S3 / FreeRTOS

Отдельный `fr01_p6_hil_metrics` записан через esptool v5.6.0
`write-flash` с явным адресом **0x10000**, DIO 80MHz/16MB.
Затем отдельный `verify-flash` HIL image — PASS (digest matched).
Мониторинг: 115200 baud, DTR/RTS false *до* открытия UART,
исключительно read, 19s bounded; никакие команды UART не отправлялись.
12 агрегированных P6HIL samples и COMPLETE получены в одном прогоне.

| Метрика | Наблюдение |
| --- | --- |
| P6HIL task | started; 12 samples; COMPLETE |
| Owner wakeups | 11 на первом sample -> 121 на последнем |
| Largest observed wake interval | 100ms |
| Guard policy | 250ms maximum (host model policy) |
| Min stack HWM free | 3332 bytes (из 4096, ESP-IDF unit=bytes) |
| Fault sample count | 0 |
| Panic/WDT/Brownout в ограниченном UART потоке | не обнаружены |
| Wi-Fi/Dahua/Telegram | НЕ запускались; отсутствует network executor |

Результат HIL acceptance oracle: **PASS для короткого idle
FreeRTOS owner runtime**. Порог 250ms не нарушен в наблюдаемом
окне. Статическая FreeRTOS-задача действительно работала; это уже
не только compile-only. Но результат не доказывает WCET, работу
под нагрузкой, отсутствие priority inversion, связь с внешним
transport, корректный reconnect без reboot или сохранение
наблюдения при реальных атаках.

Телеметрия heap_free / heap_min_free была предусмотрена в HIL
выводе, но одноразовый безопасный parser не сохранил сами
числовые значения. Тренд heap **NOT VERIFIED**; не подменять его
проверкой минимального стека.

## Возврат factory после HIL

Одноразовый локальный Python orchestration (вне Git, в `/tmp`,
права 0600) после диагностики **всегда** выполнял восстановление
в `finally` без изменения bootloader, partition table или NVS.
Операции esptool через USB-UART сопровождались предусмотренными
`--after hard-reset`, т.е. аппаратные reset были выполнены.

1. `ROLLBACK_APP_WRITE_1`: PASS.
2. `ROLLBACK_APP_VERIFY` для всех 1048576 bytes: PASS,
   digest matched сохранённого original factory.
3. `ROLLBACK_PARTITION_VERIFY` для 4096 bytes: PASS,
   digest matched.
4. Отдельный read-only UART 9s после restore:
   project `dahua_guard_s3_lab`; app version `e352dea`.
   Capture 4556 bytes; boot/reset markers есть;
   Guru Meditation, watchdog и brownout сигнатуры не найдены.
5. Порт закрыт; процесс HIL окончен.

**Результат**: HIL PASS / ROLLBACK PASS / factory boot
identity PASS. Однако это не доказательство, что мониторинг
Dahua и Telegram работает после отката; готовность реального
наблюдения требует отдельной проверки источника событий/получателя.

## Риски и непроверенные требования

- В ходе всех esptool операций намеренно происходили аппаратные
  сбросы; открытие UART также может дополнительно вызвать reset.
  Невозможно приписать каждую UART boot-сигнатуру конкретной причине.
- Нельзя трактовать 100ms наблюдений как жёсткую гарантию
  250ms на ESP32 при Wi-Fi/TLS и реальной нагрузке.
- Atomic metrics фиксируют observations; не доказывают
  освобождение fd, TLS/RPC session, callback quiescence,
  linearization при queue overflow или authenticated proof.
- HIL сборка не содержит рабочий мониторинг или reconnect:
  FR-01 остаётся PARTIAL / BLOCKED.
- При потенциальной остановке Mac/питания между Flash write и
  rollback могло бы потребоваться ручное восстановление. В этом
  фактически завершённом прогоне rollback подтверждён.
- Secure Boot / Flash Encryption отключены; их не активировали.
  Не считать factory образ защищённым от физического копирования.

## Изменённые файлы

`experiments/fr01/p6/task_adapter.c/.h`, тестовые task stubs и
`test_task_start.c`, новая отдельная
`experiments/fr01/p6/hil/` с CMake, main, sdkconfig.defaults,
README и независимым oracle; этот отчёт и STATUS/TASKS/DECISIONS.

Команды, которые НЕ выполнялись: full-chip erase, eFuse,
flash security changes, OTA, Dahua RPC, Telegram, AP cycling,
network reconnect, production/diagnostic firmware flash.
