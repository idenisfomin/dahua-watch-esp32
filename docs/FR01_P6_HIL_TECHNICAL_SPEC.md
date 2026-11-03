# FR-01/P6-HIL — отдельная измерительная ESP32-S3 сборка

Дата: 2026-11-03. Основа: d52ab15, ветка lab/fr01-p6-periodic-owner-lifecycle.
Документ утверждает проверяемую область **до исходных изменений**.

## Цель и пределы

На реальной ESP32-S3 запустить имеющийся `p6_task_start` с
`xTaskCreateStatic` / `xTaskDelayUntil` и измерить фактическую
периодичность owner observation, фатальные пропуски P6,
минимальный остаток task stack в байтах и heap-остаток.
Эксперимент не обеспечивает FR-01 recovery и не доказывает
реальную отмену TCP/TLS/RPC.

Запрещено в HIL-образе: esp_wifi_* / esp_netif, TLS/HTTP,
Dahua/Telegram, NVS, socket, AP, credentials, reboot command,
Flash erase, eFuse/secure boot/flash encryption. HIL main создаёт
P6 задачу **один раз** и выводит только агрегаты, без адресов,
SSID/MAC/IP, секретов и сырых трасс.

Для заводского наблюдателя это означает временное отключение
наблюдения, если HIL записан на единственное рабочее устройство.
Нельзя выполнять запись без подтверждённого backup, подлинности
factory-раздела и отработанной процедуры **возврата приложения**.

## Реализация

1. Не изменять `firmware/esp32s3`, diagnostic/C3 или SDK.
2. Не переключать compile-only `experiments/fr01/idf/main/main.c`.
   Создать `experiments/fr01/p6/hil` как отдельный IDF-проект.
3. Публиковать task metrics атомарно: total wakeups,
   max observed gap ms, sticky fault count, latest stack HWM bytes.
   Owner task — единственный writer. Telemetry reader не читает
   напрямую mutable P6 state; никаких гонок между задачами.
4. Агрегация должна быть доказуема mock host-тестами. Счётчики не
   означают WCET proof; `max_gap_ms>250` означает наблюдённую
   просрочку и fail-stop, а не гарантию ограничения.
5. Использовать `uxTaskGetStackHighWaterMark(NULL)` —
   ESP-IDF v5.5.6 возвращает **байты** (локальный task.h).
   Номинальный период 100ms, FreeRTOS tick 100Hz, приоритет 2,
   4096 bytes static stack, задача boot-long.
6. HIL пишет каждые ~1s не более 15 строк телеметрии, затем
   маркер COMPLETE; сама P6 задача остаётся запущенной до
   аппаратного возврата оригинального образа. Запретить рабочий
   Wi-Fi/Dahua и любой network proof в тестовом образе.

## Независимые критерии приёмки

- APP compile PASS + ELF symbols P6 and no networking calls.
- Host tests PASS: 100/250/251ms boundaries; duplicate start
  and task create failure; atomic metrics, monotonic max gap and
  retained minimum stack HWM; ASan/UBSan, Clang.
- HIL real task created; хотя бы 10 последовательных telemetry
  samples; число wakeups растёт; зафиксированы min stack-free,
  max gap, fault count, reset reason; нет неожиданного panic/WDT.
- Перед write: backup factory 1048576 bytes и SHA-256 должны
  совпасть с отчётом T201H; живой Flash chip, security, partition,
  factory identity перепроверены; откат возможен. При любом
  несовпадении — STOP без записи.
- После write: HIL image verify; собрать sanitized telemetry;
  **обязательно восстановить original factory** в том же
  аппаратном заходе и выполнить verify/boot check.
- Отметить, что возврат boot не подтверждает мониторинг
  Dahua/Telegram; это отдельная эксплуатационная проверка.

## STOP и риски

Непредвиденная разметка, revision, Flash Encryption, проблемная
серийная связь, невозможность подтвердить backup, source binary
не совпадает с factory, нехватка stack, crash/WDT, агрессивная
задержка, невозможность восстановления — FAIL/STOP; запрещено
заменять исходный образ дополнительными экспериментами.
Потеря удалённого соединения в интервале между flash и rollback
опасна: организовать локальный trap rollback и избегать
разнесённых асинхронных операций. USB RTS/DTR может вызвать reset.
