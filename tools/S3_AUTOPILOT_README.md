# S3 Autopilot — автономные проверки Dahua Guard

Дата: 2026-11-03. ТЗ: docs/S3_AUTOPILOT_SPEC.md.

## Назначение

Скрипт tools/s3_autopilot.py запускает 20 фиксированных host-тестов,
сборку ESP-IDF v5.5.6 и создаёт проверяемый JSON-отчёт. Никаких
реальных секретов, сетевых команд к Dahua, операций Flash/eFuse
или прошивки устройства в основном режиме нет.

## Основной запуск

На Mac:

    cd /Users/getapp/Projects/dahua-watch-esp32
    python3 -B tools/s3_autopilot.py

Dry-run (проверка аргументов без запуска тестов/устройств):

    python3 -B tools/s3_autopilot.py --dry-run

Быстрая проверка N1A и N2A, без сборки ESP-IDF:

    python3 -B tools/s3_autopilot.py --quick --skip-build

По умолчанию необходим чистый Git. --allow-dirty разрешает только
запуск проверок в незакоммиченном дереве, а не действия на устройствах.

Отчёты хранятся в исключённом из Git каталоге
build/s3-autopilot/report-*.json с разрешениями 0600.
В отчёте нет сырых логов, паролей, токенов, MAC/serial, IP Dahua
или дампов Flash. PASS относится только к выполненным тестам:
не означает HIL или production readiness.

## Дополнительный режим — безопасное обследование S3

Выполняется только для отдельно проверенной тестовой ESP32-S3:
read-only esptool chip-id и get-security-info. Открытие serial
само по себе может вызвать сброс и остановить мониторинг.
Не запускать для неизвестной или рабочей платы.

    python3 -B tools/s3_autopilot.py --mode inspect-esp \
      --port /dev/cu.ACTUAL_TEST_PORT --allow-serial-reset

Вместо ACTUAL_TEST_PORT указать реальный проверенный порт
тестового экземпляра. Команда не прожигает eFuse, не изменяет
Flash, не сохраняет output с ключами или серийными номерами.
Если плата/восстановление не определены, этот режим не запускать.

## Дополнительный режим — Dahua TCP reachability

Только один TCP connect+close к явно указанному RFC1918 IPv4,
без HTTP/RPC, без аутентификации и модификации учётных записей:

    python3 -B tools/s3_autopilot.py --mode probe-dahua \
      --dahua-ip 192.168.1.100 --dahua-port 8088 \
      --allow-network-probe

192.168.1.100 — иллюстративный адрес, НЕ проверенный адрес
видеорегистратора. Подставить действительный адрес только
после определения тестового стенда.

TCP PASS означает доступность порта, НЕ наличие API,
поддержку методов RPC2, безопасную аутентификацию или полный
список пользователей.

## Явно запрещённые действия

Скрипт не исполняет eFuse write/burn, полное стирание Flash,
idf.py flash, esptool write-flash/erase-flash, изменение NVS,
запись секретов, Dahua add/edit/remove users, Telegram
sendMessage, автоматический Git push или запуск фонового
планировщика.

Для физической прошивки и изменения security configuration
необходимы идентификация конкретного оборудования, проверка
backup SHA-256/rollback и отдельная авторизация операции.

## Самотестирование

    cd /Users/getapp/Projects/dahua-watch-esp32
    python3 -B -m unittest -v tools/test_s3_autopilot.py

На Mac проверено: 19 unit-тестов скрипта PASS;
в полном offline-прогоне 19 host-скриптов PASS и
ESP-IDF build PASS, без аппаратных действий.

## Предусловия

- Python 3.9+.
- Пинованный SDK: ~/esp/esp-idf-v5.5.6.
- IDF Python3.11 shim: ~/esp/.idf-python311-bin/python3.
- CMake/Ninja: /usr/local/bin (или доступный PATH).
- Для режима inspect: уже установленный esptool в .venv311.
- Нет автоматических установок SDK/пакетов или запросов секретов.
- Одновременный повторный запуск запрещён OS file lock.

Документация: docs/S3_AUTOPILOT_SPEC.md;
отчёт исходной разработки: docs/S3_AUTOPILOT_VERIFICATION.md.


## Обновление 2026-11-03: N1B0 runner
В текущем `tools/s3_autopilot.py` уже **20** host-runners;
полный запуск вместе с ESP-IDF build: 21 проверка.
Подтверждённый результат 21/21:
`docs/S3_N1B0_SECURITY_POSTURE_VERIFICATION.md`.
Ранние 19/20 числа выше относятся к предыдущей версии runner.

## N1B1/N2B0 2026-11-03: runner update
Текущая allowlist полных проверок: 21 host runner; с ESP-IDF build
22 checks. 19 Python unittest. Старые цифры выше являются
историей предыдущих версий и не относятся к новому runner.
[Новая проверка](../docs/S3_N1B1_N2B0_OFFLINE_VERIFICATION.md).

## S3-N2B1 2026-11-03 — текущий verified runner count

Текущая explicit allowlist: 22 host runners (включён
firmware/esp32s3/tests/host/run_n2b1_codec.sh);
плюс compile-only ESP-IDF build = 23 checks.
Полный повторный offline-прогон после последнего исправления: 23/23 PASS.
Python unittest для Autopilot: 19/19 PASS.
Результат: docs/S3_N2B1_OFFLINE_VERIFICATION.md.
Цифры выше в документе относятся к предыдущим версиям.
