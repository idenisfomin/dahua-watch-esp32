# S3-TGCM5 — результаты офлайн-проверок (2026-11-05)

## Контрольная точка и границы
- До начала: ветка audit/s3-rom-security-read-20261105, HEAD 3552b8e, Git clean — перепроверено на Mac.
- Создана lab/s3-tgcm5-production-profile-offline-20261105. Документация и oracle зафиксированы до валидатора коммитом 62fcaf7.
- Цель: статический production-intent и модель разделов/ключевых ролей без включения каких-либо security-функций.
- ESP-IDF установлен в /Users/getapp/esp/esp-idf-v5.5.6, tag v5.5.6. Основная прошивка S3 остаётся диагностической.

## Изменения
- docs/S3_TGCM5_PRODUCTION_PROFILE_SPEC.md — ТЗ и критерии допуска.
- docs/S3_TGCM5_KEY_OTA_ARCHITECTURE.md — роли eFuse/OTA/recovery, ограничения key capacity.
- docs/S3_TGCM5_TEST_ORACLE.md — ожидаемые негативные сценарии.
- profiles/tgcm5/production-intent.json — только кандидат, без номеров/содержимого eFuse или разрешений на release.
- profiles/tgcm5/partitions.candidate.csv — без подключения к firmware.
- tools/tgcm5_validate_profile.py — локальный валидатор структуры, release всегда BLOCKED.
- tools/test_tgcm5_profile.py — 31 тест инвариантов и негативных входов.
- Корневые README.md, ARCHITECTURE.md, DECISIONS.md, TASKS.md, STATUS.md, SECURITY_PRODUCTION_PLAN.md — статус/риски.

Исходники ESP32-S3, текущая разметка, sdkconfig/sdkconfig.defaults, TGCM4 и сторонние зависимости не изменялись.

## Реально запущенные проверки

| Проверка | Выполненная команда / настройки | Результат |
| --- | --- | --- |
| Входной Git | git status --short --branch; git rev-parse --short HEAD | PASS — clean, 3552b8e |
| Python TGCM5 | python3 -m unittest -v tools/test_tgcm5_profile.py | PASS, 31/31 |
| Базовый статус | python3 tools/tgcm5_validate_profile.py --json | exit0, structure VALID, release BLOCKED |
| Запрос release | python3 tools/tgcm5_validate_profile.py --require-release --json | exit3, structure VALID, release BLOCKED; ожидаемая блокировка |
| ESP-IDF partition tool | python3 .../components/partition_table/gen_esp32part.py --offset 0x10000 --flash-size 16MB --secure v2 profiles/tgcm5/partitions.candidate.csv TEMP.bin | PASS, verified table; TEMP.bin 3072 байта |
| Обратный разбор таблицы | gen_esp32part.py --offset 0x10000 TEMP.bin | PASS: nvs24KiB, otadata8KiB, guard_sec32KiB, phy_init4KiB, ota_0/ota_1 по7MiB |
| Регрессия Python | python3 -m unittest -v tools/test_s3_autopilot.py | PASS, 19/19 |
| Регрессия TGCM4 | bash firmware/esp32s3/tests/host/run_tg_recovery.sh | PASS, ASan/UBSan/Clang Analyzer по выводу скрипта |
| Диагностическая сборка | в firmware/esp32s3: PATH=$HOME/esp/.idf-python311-bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin, source export.sh, idf.py build | PASS после исправления PATH |
| Размер прошивки | idf.py size | PASS, .bin 0x31fb0=204720 байт; DIRAM 59843 байт; unsigned bootloader 0x4ff0 |
| Git sanitation | git diff --check, git diff --cached --check | Выполнить при финальном commit |

**Ограничение сборки:** это существующий диагностический проект с partition-table offset 0x8000, single-app и выключенной Secure Boot/Flash Encryption/NVS Encryption. Кандидат 0x10000/OTA не был внедрён, собран или прошит. Параметр --secure v2 в partition generator проверяет требования к разметке, но не собирает подписанный образ и не включает Secure Boot.

**Зафиксированные ошибки среды:** попытка idf.py build без /usr/local/bin в PATH завершилась «cmake must be available». Следующая попытка с /usr/local/bin впереди Python3.11 wrapper закончилась «idf.py: command not found»: export.sh выбрал Python 3.14, для которого нет IDF env. Исправлено порядком PATH (Python3.11 wrapper, затем /usr/local/bin). Оба неуспешных запуска не считаются пройденными тестами.

## Security review (самопроверка, не независимая экспертиза)
- Валидатор использует стандартную библиотеку Python, читает только фиксированные файлы под profiles/tgcm5. Поля JSON строго ограничены, дубликаты ключей/неизвестные поля отклоняются; данные из непроверенного partition_csv filename не используются для чтения.
- Symlink JSON/CSV отклоняется. Атакующему с правом изменять проектную файловую систему валидатор не противостоит как криптографический механизм; статический JSON не является attestation.
- Кандидат не содержит секретов/уникальных IDs/ключевых данных; BLOCK_KEY номера не назначаются. KEY_PURPOSE=USER не принимается за доказательство свободного eFuse.
- Установлены ограничения на число и назначение виртуальных key roles; XTS256 при трёх SB digest отклоняется как 7/6. В этой схеме нет свободного блока для отдельного AEAD anchor.
- Не допускаются произвольные CSV flags, factory/test, отсутствующий guard_sec, перекрытия или превышение Flash; HMAC NVS и Flash Encryption не смешиваются.
- Ветка release намеренно отсутствует: даже VALID только RELEASE_BLOCKED. Тесты не проверяют реальное жизненное состояние Flash, eFuse, ESP bootloader или NVS.
- Потенциальные остающиеся P0: действующие SB/FE OFF, неизвестная незанятость блоков, key custody, защищённый owner provisioning, физическая кнопка/entropy, независимый rollback floor/AEAD, safety stop/drain, FR-01 socket retirement, Dahua HTTP MITM и power-cut HIL.
- Проверка исходников и тестов тем же исполнителем не заменяет внешнего code/security review.

## Аппаратные действия и границы разрешения
В TGCM5 НЕ запускались serial/ROM/get-security-info/espefuse, reset, NVS/Flash/eFuse read/write, генерация ключей, прошивка, подключение к Dahua/Telegram, работа с рабочими ботами и auto-delete. Разрешение ROM R1 не переносится на provisioning. Вся work-область — файлы Mac и host-only сборка.

## Итог
**TGCM5 OFFLINE STRUCTURE PASS; PRODUCTION BLOCKED; HIL NOT RUN.**
Для следующего этапа требуется отдельный factory manifest с подтверждённым inventory блоков, ADR независимого доверенного rollback floor, схема размещения ключей/ротации и точный OTA/recovery план. Только затем формировать отдельный R2/R3 consent с Flash ranges и командами для запасной платы.
