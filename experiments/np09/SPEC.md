# NP-09 — аппаратный preflight для NP-08: контракт до реализации

Дата создания: 2026-11-06. Исходная точка, проверенная на Mac:
`lab/np08-private-loop-quiescence-20261105`, HEAD `427daa2`,
чистое рабочее дерево. Независимая ветка `lab/np09-hil-preflight-20261106`.

## Цель и граница авторизации

Подготовить **но не выполнять на устройстве** воспроизводимый HIL
для isolated ESP-IDF `esp_event` custom loop без dedicated task.
Отдельного разрешения на Flash/OTA, reset и проведение HIL нет.
В рамках NP-09 допустимы: чтение SDK, лабораторный код с compile-only
проверкой, host-проверки корректности логов и документация.
Недопустимы: `idf.py flash`, `erase-flash`, `espefuse`, reboot
устройства, изменение конфигурации/учётных записей Dahua,
запуск рабочей Telegram-сети, удаление пользователей и реальные
сетевые атаки.

## Проверенные зависимости

- SDK локально: ESP-IDF v5.5.6, настоящий `esp_event.h`,
  `esp_event.c` и FreeRTOS `task.h`.
- `esp_event_loop_create` с `task_name=NULL` создаёт loop без
  выделенного dispatcher task; `esp_event_loop_run` не гарантирует
  жёсткое соблюдение `ticks_to_run`.
- `uxTaskGetStackHighWaterMark(NULL)` возвращает минимальный
  свободный стек текущей задачи **в байтах** (SDK task.h).
- `esp_get_free_internal_heap_size`, `esp_get_minimum_free_heap_size`
  и `heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)` существуют
  в установленном SDK. Эти метрики не доказывают отсутствие утечки
  без повторных физических измерений.
- NP-08 обладает one-shot `np08_owner` и `np08_sdk_loop`
  с STOP producer leases и проверяемым unregister/delete.
  Публичные структуры и внешние callbacks могут обходить барьер;
  это лабораторная модель, а не готовый production gate.

## Реализация preflight

1. Статическая конфигурация `idf/` с **инертным app_main по умолчанию**.
   Отдельный параметр конфигурации `CONFIG_NP09_HIL_AUTORUN`
   по умолчанию `n`. Только после отдельного явного разрешения
   включить его для **лабораторной** ESP32-S3 и отдельно согласовать
   flash. Этот этап ничего на плату не загружает.
2. Функция `np09_hil_run()`, компилируемая с настоящим SDK:
   одна statically allocated NP-06 session + NP-08 owner + SDK loop;
   synthetic event base/id, без Wi-Fi и реального HTTP/TLS.
   Демонстрирует последовательность
   init/bind/open → begin synthetic worker → post exactly once →
   explicit dispatch → verified callback count →
   worker PARKED → STOP → teardown → RETIRED.
   Любой SDK/contract error — `FAIL`, без повторных попыток.
   **Никакой unsafe cleanup после отказа**.
3. Вывод в serial стандартизированными строками
   `NP09|BEGIN`, `NP09|METRIC`, `NP09|EVENT`,
   `NP09|END`; все поля фиксированы, целые значения
   метрик, только абстрактный `run=single_loop`. Никаких
   MAC, Wi-Fi SSID, токенов, ключей или account names.
4. Хостовый парсер `validate_transcript.py` отвергает пропуски,
   повторения, неправильный порядок, неполный END,
   несовпадающее число callbacks, ошибки SDK, поздние callbacks,
   нулевые/отрицательные метрики, неизвестный режим.
   **Положительная проверка означает только
   `TRANSCRIPT_SCHEMA_OK`, никогда `HIL_VERIFIED`.**
   Serial-текст не содержит криптографического attestation;
   факт работы на настоящем устройстве должен фиксировать
   оператор независимыми доказательствами.
5. Документ `docs/NP09_HIL_TEST_PLAN_20261106.md` содержит
   сценарии аппаратных fault-injection, hardware approval gate,
   стенд/rollback, критерии завершения, ресурсные метрики
   и обязательные невыполненные проверки.

## Минимальная модель угроз и ограничения

- Однократный успешный mock или device custom loop не доказывает
  завершение внешнего FreeRTOS worker, модуля esp_http_client,
  user-defined callbacks вне NP-06 или безопасность Wi-Fi reset.
- STOP не гарантирует доставку событий, уже стоящих в очереди.
  Принятый queue post может быть отброшен при удалении loop.
- Испытания с полной очередью и OOM на реальном SDK
  **не вызываются автоматически**: они требуют отдельных
  аппаратных режимов и защиты от зависаний.
- `CONFIG_NP09_HIL_AUTORUN=n` исключает запуск проверки
  при загрузке compile-only образа. Даже при autorun=y
  этот этап не авторизует flash.
- Bootloader/partition/Flash 16MB на конкретной лабораторной
  плате нужно проверить непосредственно перед будущим HIL.
  Никаких операций с eFuse и Flash Encryption.
- Время, heap/stack, CPU-core, reset reason при будущем HIL
  являются наблюдаемыми показателями, а не автоматически
  достаточным доказательством безопасности. Требуются
  повторения и независимый операторский отчёт.
- Любой hardware failure — STOP, NO PRODUCTION, ручной
  разбор первопричины, не правка тестового oracle ради PASS.

## Приёмка NP-09 без устройства

- Этот SPEC, независимый тестовый oracle и HIL-план зафиксированы
  отдельным коммитом **до** исходников.
- Host-валидатор с независимыми негативными тестами PASS.
- Отдельный ESP-IDF v5.5.6 `idf.py -DIDF_TARGET=esp32s3 build size`
  и реальные object files подтверждены.
- Безопасный build default: `CONFIG_NP09_HIL_AUTORUN=n`.
- NP-01..NP-08, TGCM, S3 Autopilot, диагностический build
  проверены после финальных изменений, если доступны.
- Отчёт фиксирует `HIL NOT RUN; REAL CALLBACK QUIESCENCE
  UNVERIFIED; PRODUCTION BLOCKED`.
