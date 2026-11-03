# Dahua Guard ESP32-S3 — проверка безопасного автозапуска

Дата: 2026-11-03. Ветка lab/s3-safe-autopilot.
База: 06a71dd. Отдельный oracle/spec до кода: 09fd1d0.

## Что реализовано

- tools/s3_autopilot.py: Python 3.9 stdlib, 19 фиксированных
  host runners, ESP-IDF v5.5.6 reconfigure/build/size,
  dry-run, quick/skip-build, Git cleanliness, bounded timeouts,
  процессная группа с cleanup при timeout, JSON report 0600,
  один исполнитель под fcntl OS lock.
- Опциональный inspect-esp: read-only esptool chip-id и
  get-security-info; только при точном serial-port и разрешении
  на потенциальный reset. Никаких Flash/eFuse writes.
- Опциональный probe-dahua: ровно TCP connect/close к
  literal RFC1918 IPv4, с тайм-аутом 3 секунды, без RPC/login.
  Это НЕ проверка полноты списка Dahua.
- tools/test_s3_autopilot.py: unit tests без устройств/сетей.
- tools/S3_AUTOPILOT_README.md: инструкция запуска и границы.
- Нет автокоммита, daemon/launchd, cron, background-обязательств.

## Фактические проверки

| Проверка | Фактический результат |
| --- | --- |
| Python unittest для autopilot | 19 PASS, 0 FAIL |
| AST/py_compile, Python 3.9.6 | PASS |
| Обычная полная команда с --allow-dirty | 20 PASS: 19 host scripts + ESP-IDF build |
| ESP-IDF v5.5.6 S3 размер .bin | 204720 байт |
| Реальный результирующий JSON | build/s3-autopilot/report-20261103T055434Z-7104.json, overall PASS |
| Dry-run mode | PASS, не запущено оборудование/сеть |
| Реальный USB/esptool inspection | NOT RUN |
| Реальный Dahua TCP probe/API | NOT RUN |
| eFuse/Flash write, аккаунты Dahua | NOT PERFORMED |
| Real Telegram/HIL/provisioning | NOT RUN, BLOCKED |
| Root of trust/NVS Encryption | NOT CONFIGURED, NOT VERIFIED |

## Разбор первоначальных отказов (не скрывать)

1. Первый реальный запуск: все 19 host runners PASS, но
   ESP-IDF build FAIL. Причина: автоматизированная
   оболочка запустила системный Python 3.9 вместо
   проверенного ESP-IDF Python-3.11 environment.
   Исправление: PATH prepends existing
   ~/esp/.idf-python311-bin, без установки новых пакетов.
2. Второй реальный запуск: 19 host PASS, но build FAIL:
   среда удалённого запуска Mac не включала /usr/local/bin;
   команда idf.py не находила CMake. Исправление: добавить
   /usr/local/bin и /opt/homebrew/bin в PATH для build.
3. Третий отдельный полный запуск: overall PASS, build PASS;
   все 20 checks подтверждены JSON отчётом. Эти ошибки
   относились к wrapper, а не к исходникам прошивки.

## Security/code self-review

- P0: автопроверки НЕ активируют защищённое provisioning,
  не гарантируют долговременную очередь, не обнаруживают
  реальные Dahua события и не подтверждают ESP32-S3 HIL.
  Стадии N1–N7 остаются BLOCKED/NOT VERIFIED.
- P1: inspect-esp может сделать reset при подключении
  к ROM. Требуется отдельно идентифицировать тестовую
  плату и убедиться в восстановлении и роли устройства.
- P1: TCP probe может оставлять запись о сетевом соединении
  на Dahua. Для рабочей сети запрещать без согласованного
  стенда. Не передавать логин, пароль или токен.
- P1: run scripts и ESP-IDF являются внешними локальными
  dependency. Чистое рабочее дерево не является
  независимым security audit их содержимого/истории.
- P2: raw тестовые логи по умолчанию подавлены ради
  отсутствия утечки секретов. Для debugging FAIL
  необходим локальный контролируемый redacted replay.
- P2: ограничение времени команды не гарантирует, что
  ESP-IDF build или Python-runner всегда укладываются
  в deadline; при timeout подпроцессы завершаются.
- P2: отчёт создан в игнорируемой папке Mac; git не
  сохраняет исторические отчёты автоматически.
- P2: текущий скрипт не устанавливает background scheduler,
  не запускает непрерывно работающий агент. Каждый вызов
  выполняет только один bounded цикл проверки.

Это self-review, а не независимый аудит.

## Итог

HOST AUTOPILOT PASS (20 из 20), UNIT PASS (19 из 19),
BUILD PASS; HIL NOT RUN, hardware security BLOCKED.
Полный N1–N7 мастер-план НЕ выполнен и НЕ может быть
объявлен готовым только по результатам этого скрипта.
