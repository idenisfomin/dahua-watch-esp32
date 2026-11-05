# S3-SEC-ROM-A1 — ТЗ неинвазивного security-аудита
Дата: 2026-11-05 Europe/Kyiv. Base7fb1182, clean
lab/s3-uart-readonly-20261105. Ветка audit/s3-security-rom-preflight-20261105.
Создано до диагностических проверок USB/tools/backup, после чтения правил.

## Цель
Разделить актуальные source/config факты, исторические UART observations
и неизвестные текущие eFuse/security states. Подготовить воспроизводимую
ROM-диагностику без её выполнения и без раскрытия key blocks.

## Разрешённые действия
Git/docs/source inspection; USB metadata без open; lsof без serial open;
версии/CLI help/исходники Espressif tools offline; backup metadata+SHA256;
официальные docs; документационные изменения и commit в отдельной ветке.
Без firmware changes/build/deployment. Старые raw UART/Flash/key contents
не выводить. Старый backup читать только потоково для checksum.

## Запреты
Не открывать serial, не вызывать ROM connect/sync, reset/RTS/DTR,
BOOT/GPIO0, stub upload, Flash/NVS/eFuse writes/erase/generation,
security enable, Telegram/Dahua. Никаких автоматических retries аппаратуры.
Даже read-only ROM registers требуют отдельного согласия на остановку
приложения/reset/open. Не переносить предыдущее UART permission.

## Подэтапы / независимые критерии
A: Git branch/HEAD/status и SDK/tool versions зафиксированы.
B: USB node+USB metadata и current lsof проверены; отсутствие lsof
совпадений не доказывает глобально свободный порт/идентичность SoC.
C: Backup owner/mode/size/hash проверены без раскрытия содержимого;
hash не означает работоспособный rollback и актуальность снимка.
D: sdkconfig/CSV/source gate/owner-HMAC/recovery сверены.
E: exact installed CLI/source: reset modes, no-stub, security-info,
selective eFuse summary, отсутствие вывода BLOCK_KEY values.
F: таблица SB/FE/eFuse/HMAC/NVS/rollback/ROM отдельно от source cfg.
G: threat/compatibility/recovery и spare-board acceptance plan.
H: report с PASS только реально выполненных non-invasive проверок;
ROM/HIL NOT RUN/BLOCKED, список точных операций для разрешения.
I: diff/secret-pattern checks, docs-only commit, clean tree.

## Ключевая исходная неопределённость
Предыдущий UART-R1 зафиксировал две boot signatures при serial open,
даже при dtr=False/rts=False; причина не установлена. Поэтому no-reset
CLI options не доказывают отсутствие reset от USB/driver/attach.
Последние значения disabled из старых ROM отчётов не считать текущими.
