# FR-01/P5 — отчёт об офлайн-реализации FreeRTOS Network Owner

Дата: 2026-11-03. Основа deaea5d, рабочая ветка
lab/fr01-p5-offline-rtos-owner. Техническое задание:
docs/FR01_P5_TECHNICAL_SPEC.md, независимые критерии:
experiments/fr01/p5/tests/ORACLE.md. Оба файла созданы
и закоммичены (3554fa5) ДО реализации.

## Реализовано

Pure-C p5_owner организует соединительные CONNECT_INTENT и
CANCEL_INTENT без сетевых операций. Ограниченные интервалы между
попытками: 1 / 2 / 4 / 8 / 16 / 32 / 60 секунд, затем потолок
60 секунд; успешный модельный proof сбрасывает счётчик.
После CONNECT_INTENT обязательно ACK в пределах 2000 мс;
отсутствие ACK на deadline => sticky P5_FAULT без повторов
неизвестной операции. ACK означает лишь ответ executor, а не
настоящий Wi-Fi, IP, SSL или ONLINE.

Изолированный p5_rtos реализует static xQueueCreateStatic для
16 p3_hint_kind событий (task context only), неблокирующую
xQueueSend и xQueueReceive, sticky atomic overflow. Queue обработана
в owner pump, после обработки проверяется overflow. Единственная
задача, которой разрешено менять P4/P5 owner, должна вызывать pump,
но НИ ОДНА настоящая FreeRTOS owner task здесь не создаётся.

P2 drain cancellation возвращает ticket для внешнего executor.
Completion success — допущение о проверенном закрытии ресурсов,
а не реализованная socket-функция. До действительного завершения
TCP/TLS/RPC любые гарантии отмены и восстановления отсутствуют.

## Выполненные проверки (реальные команды)

1. sh experiments/fr01/p5/tests/run.sh — PASS.
   C11 -Wall -Wextra -Werror -pedantic + ASan/UBSan.
   30000 полных модельных reconnect cycles из 1000 запусков;
   проверены CONNECT, ACK, bounded retry, успешный/ошибочный
   probe, модельный допуск и revoke, timeout, стоп, overflow time.
   Clang Analyzer PASS.
2. P5_TSAN=1 sh experiments/fr01/p5/tests/run_bridge.sh — PASS.
   Host fake FreeRTOS queue; 20000 post от двух producers,
   16-slot overflow sticky; отдельный сценарий 2 producers
   плюс 1 owner, ThreadSanitizer PASS, Clang Analyzer PASS.
   Хостовые pthread mutex НЕ подтверждают гарантий FreeRTOS.
3. Mutation experiment: во ВРЕМЕННОЙ копии owner.c
   отключена проверка ACK timeout. Основной test_owner
   завершился ожидаемым RED, exit 134, утверждение
   p5_poll(&o,3000).kind==P5_FAULT_INTENT. Исходный репозиторий
   этой инъекцией не менялся.
4. ESP-IDF v5.5.6 SHA 880a203a, target ESP32-S3,
   experimental idf.py -DIDF_TARGET=esp32s3 reconfigure build size:
   PASS, bin 196928 bytes, image 196813 bytes,
   bootloader 0x4ff0. Только compile-only app; NOT FLASHED.
   Обёртка использует реальные FreeRTOS API/headers для сборки;
   host tests используют заглушки из tests/stubs/.
5. python3 experiments/fr01/tests/check_isolation.py — PASS:
   production units 976 / bin204720, diagnostic units 964 /
   bin739152, experimental units 969 / bin196928.
   Новые P5 TU/symbols присутствуют только в experimental ELF.
   Production/diagnostic/C3 исходники не изменены. Повторная
   компиляция production/diagnostic не выполнялась.
6. P1/P2 (включая independent/TSan), P3, P4 (independent/TSan),
   P5, Wi-Fi STA service и Wi-Fi link state host regressions — PASS.
   Логи проверки хранятся локально вне Git в /tmp.

ОШИБКА проверяющего скрипта: при первом прогоне isolation
переменная name для symbol loop затёрла имя image. После
исправления Python-скрипта, без изменений продакшн кода,
isolation PASS.

## Security review — риски и недоказанные свойства

| Приоритет для интеграции | Что остаётся |
|---|---|
| P1 | Fake proof_ok/challenge_ok может быть true без TLS, challenge, certificate/hostname проверки; NETWORK_VALIDATED не реализован |
| P1 | P5 не вызывает esp_wifi_connect и не снимает production connect_used; физическое переподключение без reboot НЕ доказано |
| P1 | CANCEL_INTENT не отменяет реальный I/O, success completion доверен вызывающему, cleanup не подтверждён |
| P1 | P5 owner tick зависит от вызывающей задачи: зависание или starvation нарушает real-time гарантии; 2s ACK/15s lease не являются аппаратной гарантией |
| P1 | Overflow flag выставляется producer атомарно, но до обработки owner может оставаться старый P4 OPEN; между последней проверкой overflow и возвратом CONNECT_INTENT существует гонка публикации. Строгий barrier не реализован |
| P1 | FreeRTOS handler unregister/quiescence, безопасное удаление очереди и re-init пока не доказаны; queue живёт boot-long |
| P2 | P5 max one CONNECT_INTENT/minute при длительной недоступности AP — политика только для исследования, SLA и jitter не утверждены |
| P2 | HOST fake queue/TSan не доказывает FreeRTOS scheduling, ISR behavior, priority inversion, реальную RAM/stack нагрузку |
| P2 | Dahua HTTP остаётся незащищённым на активной недоверенной LAN; TLS Telegram не доказывает подлинность DVR |

Из-за отсутствия real producer barrier, actual cancel proof и
живой диагностики не выполнены требования FR-01/FR-07 для production.
Silent-loss без callback и stale snapshot — нерешённый риск
во всех офлайн P3/P4/P5 моделях. Нельзя считать P5_ONLINE состоянием
без внешнего, строго проверенного аутентифицированного peer proof.

## Итоговый статус

P5 OFFLINE — частичный PASS: pure C и compile-only FreeRTOS queue
контракт, тесты/статический анализ/проверки изоляции.
Полный FR-01 — PARTIAL / BLOCKED.
Реальное AP loss/reconnect, TLS, сетевые ресурсы, Dahua, Telegram,
FreeRTOS owner task/HIL, power-loss — NOT RUN.

Следующий проверяемый шаг: проектирование и отдельный host+SDK
тест критической секции publish-fault/admission и настоящего
FreeRTOS task owner с моделируемыми событиями, bounded wakeup
и fake I/O resources. Это НЕ включение в production, до HIL
потребуется отдельное разрешение пользователя.
