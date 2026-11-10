# NP-09/H05 — удержание SDK lease, исправление фазовой гонки

Дата проверки: 2026-11-07. Ветка: `lab/np09-h05-held-sdk-20261107`.
**H05 HOST VERIFIED; H05 HIL NOT RUN; PRODUCTION BLOCKED.**

> Обновление 2026-11-08: после этой записи выполнен один физический прогон success-пути; актуальный статус по измерениям — в [отчёте аудита](NP09_H05_INDEPENDENT_AUDIT_20261108.md). Фраза «HIL NOT RUN» выше относится к моменту 2026-11-07.

## Основание и границы

ESP-IDF v5.5.6, SDK commit `880a203ae603d08a94d06aa01e0d6761958e5e9e`.
В `components/esp_event/esp_event.c` метод `esp_event_post_to`
содержит `xSemaphoreTakeRecursive(loop->mutex,ticks_to_wait)`
и `xQueueSendToBack(...,ticks_to_wait)`. В экспериментальном
`np08_sdk_post_bounded` lease берётся до обращения к SDK,
освобождается после возврата из SDK.

H05 требует STOP во время удерживаемой producer lease.
Host fake может точно остановить вызов `esp_event_post_to`;
реальный ESP-IDF такого контролируемого барьера не предоставляет.
Поэтому результаты host нельзя записывать как аппаратный H05 PASS.

До кода зафиксированы два независимых oracle:
- `docs/NP09_H05_HELD_SDK_ORACLE_20261107.md` — commit `b4a4610`.
- `docs/NP09_H05_PHASE_LEASE_RACE_ORACLE_20261107.md` —
  commit `79884cb`.

## Фактический дефект и исправление

В прежнем `np08_owner_can_unregister()` сначала читалась
`phase=STOPPED`, затем `leases`. При concurrent SDK error
другой поток успевал опубликовать `phase=FAILED` и
освободить последнюю lease до нуля после первой проверки phase.
Владелец видел `leases=0` и вызывал SDK unregister.
Повторная проверка phase в `np08_owner_unregistered`
была уже **после** вызова SDK, слишком поздно.

Проверено тестовой инструментированной **временной копией**
реального `loop_owner.c` и pthread fake:
- Старый алгоритм: **FAIL**, H05 assertion обнаружила
  ненулевой счётчик SDK unregister при уже опубликованном FAILED.
- Исправленный алгоритм: **PASS**, `NP08_QUARANTINED`,
  SDK unregister/delete **0/0**.
- Второй независимый отрицательный mutant отключал guard
  `lease_count`; H05 выявил преждевременное освобождение.

Фикс `experiments/np08/loop_owner.c`: после seq_cst
наблюдения `leases=0` выполняется дополнительное acquire-чтение
`phase` перед разрешением unregister. SDK producer публикует
FAILED release **до** seq_cst decrement lease.
Это закрывает проверенное чередование в модели C11
при условии, что все producers соблюдают NP08 lease protocol.

Код и тесты сохранены в commit `07e3bec`:
- `experiments/np08/loop_owner.c`: 7 строк исправления.
- `experiments/np09/tests/h05_held_sdk_host.c`.
- `experiments/np09/tests/run_h05.sh`.

## Реально выполненные проверки

| Команда/набор | Результат |
| --- | --- |
| `sh experiments/np09/tests/run_h05.sh` | **PASS**: 11 pthread runs, success/error/timeout/no-entered, 2 negative mutants, детерминированная гонка, ASan/UBSan/Clang analyzer |
| `sh experiments/np01..np08/tests/run.sh` (по каждой директории) | **8/8 PASS**, старые R41/R44/R50 сохранены |
| `sh experiments/np09/tests/run.sh`, `run_h03.sh`, `run_h04.sh` | **3/3 PASS** |
| `python3 -m unittest discover -s tools -p 'test_tgcm*.py' -q` | **212/212 PASS** |
| `python3 tools/s3_autopilot.py --mode offline --skip-build` | **30/30 PASS**, отчёт `build/s3-autopilot/report-20261107T162409Z-43420.json` |
| `idf.py -DIDF_TARGET=esp32s3 build size` в NP09 default | **PASS**, все H02/H03/H04 AUTORUN=n |
| `idf.py -B build_h04_checked_16mb ... build size` | **PASS**, пересобран NP08 fix, H04 AUTORUN=y |
| `idf.py -DIDF_TARGET=esp32s3 build size` в `firmware/esp32s3` | **PASS**, диагностическое приложение |

Первый запуск Clang Analyzer в новом runner завершился
FAIL из-за неправильного формата аргумента `-I`.
После исправления **команды**, без изменения frozen oracle или
проверяемого алгоритма, все тесты повторены и прошли.

## Ограничения и security review

- H05 **на физической ESP32 не запускался**. Наличие NP08 lease=1
  ещё не доказывает нахождение внутри настоящего SDK.
- В timeout-тесте boot-lifetime context намеренно не retire;
  только host harness открывает фиктивную блокировку и join
  для безопасного завершения pthread. Это не device recovery.
- Используется прежний fake NP08 SDK fixture; дополнительные
  мутации проверяют чувствительность H05, но не эквивалентны
  стороннему аудиту и реальному ESP-IDF scheduler.
- H06–H11, H13 real TCP/TLS, FreeRTOS worker join,
  Wi-Fi recovery, Dahua/Telegram end-to-end, NVS Encryption,
  Secure Boot, Flash Encryption остаются неподтверждёнными.
- В H05 **не выполнялись** операции с платой, запись Flash/eFuse,
  erase, OTA, NVS, сетью, Telegram и аккаунтами Dahua.
  `firmware/esp32s3` исходники не изменялись.

**Следующий gate:** отдельный независимый HIL oracle с
достоверным SDK-entered witness, ограниченная лабораторная
сборка, свежая приватная копия Flash, проверенный rollback.
Нельзя объявлять physical H05 PASS без такого доказательства.
Production и auto-delete остаются BLOCKED.
