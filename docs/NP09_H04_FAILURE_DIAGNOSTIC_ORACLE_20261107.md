# NP-09/H04 — отрицательный oracle диагностирования реального HIL failure

Дата: 2026-11-07. Исходный frozen positive oracle:
`docs/NP09_H04_SMP_ORACLE_20261107.md`, commit `76d305e`.
Этот документ является **добавочным отрицательным oracle** и не
изменяет ни одного ранее определённого ожидаемого результата.

## Реально наблюдавшийся первый H04 HIL

- Реальная ESP32-S3 rev v0.2, Flash 16MB, H04 app-only
  образ SHA-256
  `9a24a80c972c2c0946c4184aec46c5f6b86620b33276a0de8cdbbf2a4bae93a4`.
- 2026-11-07: `write_flash`/отдельный `verify_flash` на 0x10000 — PASS.
- UART: `NP09H04|BEGIN`, `EVENT ready producers=4 cores=2`,
  `EVENT wave_ack status=fail`, `END result=fail`.
  Нет ни одной строки `wave n=1`; H04 bounded HIL **FAIL**.
- Автоматическая попытка rollback выполнялась всегда: original
  factory app 1MiB `write_flash` + `verify_flash` PASS.
  Postrollback readback 65536 bytes boot/partition/NVS/PHY bytewise
  equal preflash; UART снова запустил S3 memory diagnostic.
- Никаких секретов, Dahua/Telegram requests, eFuse/NVS writes,
  destructive account operations или публикации flash backup.
- Первопричина FAIL **не установлена**. Гипотезы: ACK timeout,
  неожиданное значение NP08_status, неверный core-id,
  несогласованный ACK producer. Выбирать одну без данных нельзя.

## Требования к новому fail-only instrumentation

- D01: при H04 `wave_ack` или `late` FAIL, перед уже существующим
  `EVENT ... status=fail` вывести ровно один bounded frame
  `NP09H04|DIAG|stage=wave_ack|wave=N|ack=A,B,C,D|result=R,S,T,U|core=V,W,X,Y|leases=L|hits=H|phase=P`.
  Длины числовых полей и количество producer ограничены фиксированным
  массивом [4], никакой свободной строки от внешнего устройства.
- D02: значения ACK, result, core читаются atomically
  с `memory_order_acquire`; NP08 phase/leases из текущих atomics.
  Сохранить статические producer контексты, не делать unsafe teardown
  в ветке ошибки.
- D03: успешный transcript H04 **побайтно прежний**, без новых
  `NP09H04|DIAG` и с теми же 15 кадрами; независимый положительный
  parser и 20 тестов не менять.
- D04: негативные host fault-injection (`wrong_core`,
  `drop_wave_ack`, SDK post error) дают диагностический frame,
  exit !=0; parser отвергает log с `DIAG` и FAIL.
- D05: даже если новая диагностика объяснит первый отказ,
  нельзя ослаблять core/ACK/NP08 проверки, менять ожидаемые 32
  accepted или признавать HIL PASS без **нового** физического теста.
- D06: повторная аппаратная проверка допускается только при
  подтверждении того же лабораторного устройства, fresh backup,
  hash, partition, обязательном restore и readback. При
  повторной ошибке H04 остаётся FAIL и выполняется root-cause
  анализ до дальнейшей аппаратной попытки.

Это не H05, не нагрузочный H09, не HIL real TLS и не
доказательство безопасности при произвольном SMP interleaving.
PRODUCTION остаётся BLOCKED.
