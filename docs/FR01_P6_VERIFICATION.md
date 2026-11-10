# FR-01/P6 — результаты реализации и review

Дата: 2026-11-03. База 74f2f03. Ветка
lab/fr01-p6-periodic-owner-lifecycle. SDK ESP-IDF v5.5.6,
локальный commit 880a203a. ТЗ и независимый oracle созданы
перед реализацией, первый Git-коммит этапа 5a26b3b.

## Подтверждённые результаты

1. В experiments/fr01/p6/lifecycle.{c,h} реализован host-only
   serial owner, проверяющий интервал между обработками. Порог:
   250мс допустим, 251мс -> sticky fault. Период и порог —
   экспериментальная политика, не гарантированная deadline на ESP32.
2. P2 resource tickets учитываются в 8 mock slots; CANCEL_INTENT
   не освобождает ресурс. Exact ticket и released=true требуются для
   model completion. Stale/duplicate не завершают другую операцию.
   released=false -> D_BLOCKED. Реального socket/TLS cleanup нет.
3. task_adapter.c использует реальные SDK xTaskCreateStatic,
   xTaskDelayUntil, esp_timer_get_time, статический TCB + стек
   4096 байт, приоритет 2, период 100мс. При неожиданном intent
   без executor будет инициирован fail-closed. Точка входа задачи
   есть в experimental ELF, но task в app_main НЕ запускается:
   ссылка удерживается через volatile false compile-only guard.
   Измерения task stack high watermark на железе отсутствуют.
4. Compile-only ESP32-S3 build PASS, image 198133 байт,
   .bin 198256 байт. Bootloader 0x4ff0 байт. P6 source files
   входят только в experiment FR01 target; existing production
   .bin 204720 bytes и diagnostic .bin 739152 bytes. Исходники
   production/diagnostic/C3 не менялись.

## Реально выполненные тесты

- sh experiments/fr01/p6/tests/run.sh — PASS: ASan/UBSan,
  periodicity 250/251, exact retire/stale ticket, fail cleanup,
  missing completion timeout, queue overflow; Clang Analyzer.
- sh experiments/fr01/p6/tests/run_task_mock.sh — PASS:
  host FreeRTOS mock, static stack bytes==4096, successful/duplicate
  start and failed xTaskCreateStatic, no real scheduler execution.
- sh experiments/fr01/p6/tests/run_independent.sh — PASS:
  4500 standalone variants, 13500 checks of admitted resource,
  cancel, matching/stale completion, failed cleanup and timeout;
  ASan/UBSan + Clang Analyzer.
- Mutation in temporary /tmp copy: disabled all P6 gap checks
  -> EXPECTED RED exit134 at assertion p6_step(701)==FAULT.
  Real source/tests unchanged by mutation.
- P1/P2/P3/P4/P5 host suites including P2/P4/P5 TSan wrappers,
  Wi-Fi STA host tests and Wi-Fi link state: PASS when rerun.
- ESP-IDF v5.5.6 reconfigure build size and
  experiments/fr01/tests/check_isolation.py — PASS:
  976 production, 964 diagnostic, 971 experimental compilation units.
  Rebuild of production/diagnostic binaries NOT RUN this pass;
  older build artifacts used for graph and symbol inspection.

## Самопроверка безопасности — интеграционные блокеры

| Severity | Ограничение | Следующий критерий |
|---|---|---|
| P1 | 100мс вызов задачи не гарантирует обработку за 250мс при высокой нагрузке/зависании | Separate HIL time/CPU/priority inversion/stack measurement |
| P1 | HOST Boolean released=true не доказывает закрытие fd/TLS/RPC | Actual I/O owner contract, verified socket cancellation+retirement |
| P1 | P5 queue overflow может быть опубликован после проверки owner и до CONNECT intent / admission | Протокол синхронизации и linearization либо fail-closed exec gate |
| P1 | P3 positive proof в host — только mock; IP и Wi-Fi hints не удостоверяют TLS/Dahua | Real authenticated challenge and per-operation trust |
| P1 | P6 не вызывает esp_wifi_connect; production connect_used остаётся | Separate SDK retry ownership + hardware AP loss/rejoin |
| P2 | xTaskCreateStatic успешен в SDK компиляции, но task не выполнялась; buffer/stack real HWM не измерены | HIL on spare ESP32-S3, explicit permission |
| P2 | Boot-static lifetime без доказанной quiescence, нет безопасного shutdown task/queue | Lifecycle testing of event unregister and resource release |
| P2 | Completion outside 250ms owner observation forces fault but does not physically stop I/O | Bounded actual cancellation+watchdog proof |

P6 API не защищён от недоверенного прямого caller, способного писать
состояние P5/P4; однопоточная сериализация остаётся обязательным
неподтверждённым требованием интеграции. Очередь P5 со sticky atomic
overflow ограничивает, но не линеаризует допуск относительно всех
конкурентных callbacks. Никаких claims о real NETWORK_VALIDATED.

Отдельно проверено: host test создания задачи впервые не собрался
из-за некорректного include FreeRTOS.h в fake header. Путь заголовка
исправлен в tests/stubs, финальные тесты PASS. SDK не изменялся.

## Статус

P6 OFFLINE: PASS тестовых контрактов и компиляции, NOT VERIFIED runtime
FreeRTOS task, hardware scheduling, callback quiescence, actual I/O,
reconnect без reboot. FR-01 PARTIAL / BLOCKED. HIL/Flash/Wi-Fi/Dahua/
Telegram/NVS/eFuse: NOT RUN. Push/merge отсутствуют.

Официальная справка об API:
https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/system/freertos_idf.html
https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-guides/performance/ram-usage.html
