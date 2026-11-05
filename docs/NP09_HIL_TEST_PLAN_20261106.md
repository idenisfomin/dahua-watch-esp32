# NP-09 — план аппаратных испытаний synthetic event loop

**Статус при подготовке: план / compile-only, hardware authorization
не выдана, HIL НЕ ВЫПОЛНЕН.**

## 1. Измеряемая система

Цель: отдельная лабораторная ESP32-S3-N16R8 (ревизию, фактическую
Flash/PSRAM, статус загрузчика и вывод ROM проверять **на конкретной**
плате перед тестом; историю T104 HIL нельзя автоматически переносить
на этот новый firmware). Версия SDK сборки должна быть точно v5.5.6.

Исходники: isolated `experiments/np09/idf/`,
`experiments/np08/sdk_owned_loop.[ch]`,
`experiments/np08/loop_owner.[ch]`,
`experiments/np06/worker_contract.[ch]`.
Никаких вызовов Dahua/Telegram, Wi-Fi, NVS, OTA, Secure Boot, eFuse,
Flash Encryption, сетевых портов или auto-delete.

## 2. Предварительные блокеры и разрешения

До hardware run необходимо отдельное прямое разрешение владельца на:
**указанную лабораторную плату** (отличить от рабочей),
прошивку конкретного experimental image и serial-monitor,
а для power-cut/reset/OOM — отдельное согласование
соответствующих вмешательств. Разрешение «продолжай» не
заменяет индивидуальную санкцию на прошивку.

Перед записью в Flash: документировать устройство и его recovery path,
наличие чистого исходного build, полный текущий boot/partition layout,
сохраняемый бэкап по утверждённой процедуре (без помещения
секретов/дампов в Git/отчёт), SHA-256 артефакта, порт, контроль
питания/USB-UART. Никогда не применять `erase-flash`
или аппаратные security eFuse в этом эксперименте.

Загрузочная конфигурация NP09 по умолчанию **не запускает** HIL.
Нужен отдельный review параметра `CONFIG_NP09_HIL_AUTORUN=y`,
настроек memory safety и image partition **после** санкции.
Не выдавать compile-only образ с default Flash 2MB за
безопасный для конкретной S3-N16R8.

## 3. Сценарии, зависимость, критерии и сбор доказательств

| ID | Испытание на оборудовании | Критерий приёмки | Пока |
| --- | --- | --- | --- |
| H01 | Проверка identity/revision, boot reason, версии SDK | Совпадение с подтверждённой платой и артефактом; сохранён протокол | NOT RUN |
| H02 | Synthetic single-owner event loop без dedicated task | callback один раз; owner events open→post→dispatch→park→stop→retire | NOT RUN |
| H03 | Запрет позднего callback после STOP | Ни один synthetic callback не обрабатывает owner context после STOP; instrumented counter=0 | NOT RUN |
| H04 | 2–4 producer, 2 ядра, равномерный поток событий | Ограниченная очередь, точные счетчики принятых/отклонённых и завершение leases; без data race | NOT RUN |
| H05 | STOP при удерживаемом producer внутри SDK | До окончания lease нет unregister/delete; после подтверждённого завершения — deterministic transition | NOT RUN |
| H06 | STOP во время callback/dispatch | Нет premature unregister/delete; завершённый callback не использует освобождённые данные | NOT RUN |
| H07 | Очередь size=8 переполнена | Failure -> quarantine, без несанкционированного retry и ложно успешного retire | NOT RUN |
| H08 | Неудачная аллокация SDK loop/handler | Fail closed, без повторной отправки; точный fault location; контекст не освобождается при риске | NOT RUN |
| H09 | Нагрузочный цикл / повторные cold boots на выделенной плате | Наблюдаемый heap/stack high-water, отсутствие убывающего тренда при фиксированных условиях; количественные пороги устанавливаются до серийных HIL | NOT RUN |
| H10 | Внезапный reset / отключение питания в безопасных точках | Не происходит silent success/replay; reset recovery требует отдельного generation/ledger | NOT RUN |
| H11 | Watchdog/timeout для зависшего producer | Не даёт владельцу освободить используемый контекст, timeout переходит в quarantine | NOT RUN |
| H12 | Serial log validation и независимые снимки | Валидатор показывает SCHEMA_OK, оператор подтверждает device + hash; не признаёт HIL на основании текста лога | NOT RUN |
| H13 | Ресурсы lwIP/HTTP/TLS после реального close | **Не относится к NP-09 synthetic harness**, отдельный будущий этап | BLOCKED |

H04–H11 **не реализованы как автоматические тесты в NP-09**.
Они перечислены как обязательные независимые аппаратные этапы.
Компиляция H02 или P01–P22 их не закрывает.

## 4. Метрики и независимый оракул

При будущем H02 печатать строго `NP09|...` с порядком:
BEGIN → METRIC(before) → EVENT(open) → EVENT(post) →
EVENT(dispatch) → EVENT(park) → EVENT(stop) →
EVENT(retire) → METRIC(after) → END(pass).
В BEGIN — mode=single_loop, sdk=5.5.6, run=single_loop.
В END — hits=1, result=pass. В callback дополнительно
проверяется task identity с `xTaskGetCurrentTaskHandle`:
`callback_owner=true`, иначе failure. Никаких username/MAC.

Метрики измеряются вокруг операции:
`esp_get_free_internal_heap_size()`,
`esp_get_minimum_free_heap_size()`,
`heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)`,
`uxTaskGetStackHighWaterMark(NULL)` (возвращает **байты**).
Не использовать значений без серии измерений и конфигурации.
Если хоть один показатель равен нулю либо падает до неприемлемого
уровня, испытание требует расследования, а не automatic release.

Хост-валидатор проверяет **только последовательность и арифметику**.
Строка `SCHEMA_OK (NOT_HIL_VERIFIED)` означает лишь
синтаксическую/семантическую непротиворечивость лога.
Лог допускает подделку и не является криптографическим
доказательством загрузки конкретного двоичного образа.
Физический протокол должен включать независимые operator checks,
SHA-256 прошивки, serial capture и результаты read-only
идентификации платы (без раскрытия уникальных идентификаторов).

## 5. Порядок HIL и остановка

После разрешения:
1. Изолированная лабораторная сеть без Dahua/Telegram, подтверждение
   USB board/backup/recovery и SHA-256 build.
2. Отдельный opt-in autorun в Kconfig, clean build, инженерный review
   размера flash/partition прежде чем обсуждать `flash`.
3. H01–H03 только. При любой ошибке — фиксация лога,
   отключение теста, анализ причин, никаких auto-retry.
4. Нагрузочные H04–H11 только после дополнительного независимого
   плана, валидатора и критериев; never run all fault modes together.
5. Повторная приёмка после каждой правки, сравнение с frozen oracle,
   подробный отчёт без секретов.

Порог перехода к production **не определён**:
не подтверждены Wi-Fi admission, TLS close/cleanup,
FreeRTOS worker join/callback drain, persistent security storage
и реальный Dahua API. H02 PASS никогда не означает, что
NP-03/NP-07 может публиковать разрешение на реальный транспорт.
