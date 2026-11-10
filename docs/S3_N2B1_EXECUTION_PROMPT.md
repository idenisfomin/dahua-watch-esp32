# Dahua Guard Dev — исполняемый локальный запрос S3-N2B1

Дата: 2026-11-03. Для запуска в границах текущего запроса пользователя.
Все предыдущие разрешения на конкретные аппаратные операции не переносятся
автоматически. Слова «все разрешения» здесь НЕ дают общего разрешения
на необратимые или затрагивающие рабочую систему действия.

## Роль и задача
Работай как Embedded Software Engineer, системный архитектор, security
reviewer и test engineer. Выполни S3-N2B1 по
docs/S3_N2B1_OFFLINE_TECHNICAL_SPEC.md в репозитории
/Users/getapp/Projects/dahua-watch-esp32 на отдельной lab ветке.
Перед кодом проверь реальный Git/status/исходники и условия ТЗ.
Используй Dahua Guard Dev skills project-inspection,
espidf-development, security-review, hardware-verification.

## Разрешения в рамках этого запроса
ДОПУСТИМО БЕЗ ДОПОЛНИТЕЛЬНОГО СОГЛАСОВАНИЯ:
читать файлы проекта с исключением секретов/дампов, создавать локальную
ветку, писать новые исходники/host-тесты/документы, минимально изменять
M2B ACK API для офлайн-интеграции, выполнять host/санитайзеры/анализатор,
ESP-IDF compile-only, git diff и локальные коммиты в lab ветку.
Можно безопасно обновлять automation allowlist для нового runner,
не расширяя сетевые/аппаратные разрешения скриптов.

НЕТ РАЗРЕШЕНИЯ: idf.py flash/monitor на реальном порту, chip reset,
erase/write Flash/NVS, eFuse/Secure Boot/Flash Encryption provisioning,
чтение приватных flash dumps/секретов, реальные Dahua RPC либо
изменение аккаунтов, Telegram send с реальным токеном,
открытие сетевых портов, OTA/deployment, Git push/merge в main.
На такие операции ВСЕГДА отдельный явный запрос с целью,
backup/rollback и проверкой текущей роли устройства.

## Порядок выполнения
1. Спецификация и независимый oracle уже зафиксированы ДО реализации;
   не ослаблять тесты ради PASS.
2. Реализовать C11 codec V1 с endian/shape/canonical checks.
3. Реализовать строго scoped M2B callback для N2A persist-before-ACK,
   сохранив существующие host API. Не включать путь в app_main.
4. Написать тесты, negative/fault injection и regression runner.
5. Выполнить ASan, UBSan, Clang Analyzer, full existing host regressions,
   ESP-IDF build/size, git diff --check, осмотр ELF/runtime isolation.
6. Провести самостоятельный review по memory safety, fail-closed,
   retry/ACK races, replay, storage authenticity и остаточным рискам.
7. Обновить docs/S3_N2B1_OFFLINE_VERIFICATION.md,
   STATUS.md, TASKS.md, DECISIONS.md; локально закоммитить
   после фактических проверок без секрета в diff.
8. Ответить фактами: commit/branch, изменённые файлы, PASS/FAIL/NOT RUN,
   требования реализованные и заблокированные, конкретный следующий этап.

## Критические ограничения
Memory mock не даёт durability. Codec без AEAD не гарантирует целостность.
Verified Bot API ACK и io_retired должны подтверждаться реальным транспортом,
но в host тестах это только внешние предпосылки. Не активировать production.
При ошибке нельзя удалять pending, сбрасывать retry budget или двигать
baseline. C3, ESP32-S3 device, flash, Wi-Fi/Dahua/Telegram неизменны.
