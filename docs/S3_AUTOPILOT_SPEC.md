# S3 AUTOPILOT — автономный проверочный скрипт на Mac (ТЗ до кода)

Дата: 2026-11-03. База `06a71dd`, ветка `lab/s3-safe-autopilot`.
**Состояние:** ТЗ/независимый oracle. Это не разрешение на прожиг eFuse,
прошивку рабочей платы, очистку Flash или изменение аккаунтов Dahua.

## Задача

Создать `tools/s3_autopilot.py` для Python 3.9+ с фиксированным
allowlist доступных host-тестов, сборкой ESP-IDF v5.5.6 и
структурированным отчётом по N1–N7. Он должен автономно
запускать проверяемую безвредную часть разработки, не
попадать в секреты и не заявлять HIL PASS вместо build.

## Режимы

1. `offline` (по умолчанию): проверка Git/известных исходников,
   19 явных host regression runners, проверка compile/build/size
   pinned ESP-IDF, sha256 готового `.bin` без публикации содержимого,
   status N1..N7 и JSON отчёт под `build/s3-autopilot/` (gitignored).
   Вся работа в рабочем репозитории, без `git add/commit/merge`.
2. `inspect-esp`: отдельный read-only запрос esptool на
   **явно выбранном** serial-port, с флагом
   `--allow-serial-reset`, потому что открытие порта и вход
   в ROM загрузчик может вызвать физический reset. Перед
   запуском проверять chip=esp32s3; конкретная плата/роль
   должна быть известна оператору. Не считывать весь Flash,
   ключи, MAC/пароли в отчёт, не вызывать write/erase.
3. `probe-dahua`: **только один TCP connect/close** к
   явно указанному IP из private LAN и указанному порту.
   Не отправлять HTTP/RPC/логин/пароли, не менять Dahua,
   не считать TCP connect доказательством read-only API.
   Режим только с `--allow-network-probe`. Отчёт не хранит IP.
4. `dry-run`: проверка конфигурации и список выбранных шагов
   без test/build/device/network команд; no JSON secret fields.

Запрещены в этом скрипте **любые** команды eFuse write/burn,
Flash write/erase, изменение сетевой конфигурации, GPIO,
USB Serial CLI настройки, Dahua user add/edit/delete, Telegram
sendMessage и доступ к токенам/паролям. Нельзя пытаться
обойти gate повышением роли пользователя или `sudo`.

Реальные destructive функции должны иметь собственный
отдельный транзакционный оркестратор, конкретную плату,
доказанный backup SHA-256, rollback, recovery, заранее
определённые критерии и отдельное разрешение на операцию.
Общее «пусть выполняет» не проверяет этих условий.

## Инварианты

- Default `offline` не открывает serial и не создаёт исходящих
  сетевых соединений (за исключением обычных команд SDK build,
  которые не должны обращаться к реальным устройствам).
- Каждая команда запускается с фиксированным argv allowlist;
  неподтверждённые аргументы не вставляются в shell.
- Нет секретов в stdout/JSON/файлах проекта; stdout/stderr
  runner/build подавляются, в report только имя, rc, duration,
  PASS/FAIL/TIMEOUT и ограниченная техническая метрика.
- Не принимать грязный Git по умолчанию; есть явный
  `--allow-dirty` для разработки, он не снимает другие gates.
- Один процесс-исполнитель (`flock`), atomic JSON report 0600,
  без записи несанкционированных файлов и без автокоммита.
- Timeout test/build/device ограничены, subprocess group
  завершается при timeout; `--dry-run` не вызывает side effects.
- Невозможность запуска SDK/теста => FAIL, но не false PASS.
- По всем N1–N7 report `production_status=BLOCKED`; S3
  hardware/root of trust/read-only Dahua API не доказаны.
- `inspect-esp` не принимает путь вне `/dev/cu.*` или `/dev/tty.*`,
  проверяет существование устройства до открытия, не выбирает
  автоматически среди нескольких портов.
- `probe-dahua` отказывает DNS names/public/localhost;
  допускает только приватный RFC1918 IPv4, tcp timeout 3 sec.

## Независимый oracle перед кодом

A01: offline dirty Git -> BLOCKED no subprocess tests.
A02: offline clean -> все 19 тестов и build, JSON mode=offline;
     status production NOT VERIFIED, не HIL PASS.
A03: failing runner -> exit !=0, report FAIL, no PASS summary.
A04: timeout -> terminate process group; FAIL/TIMEOUT.
A05: dry-run -> ничего не исполнять и не открывать устройство.
A06: inspect без порта/allow-serial-reset -> CLI reject.
A07: inspect недействительного порта -> CLI reject.
A08: inspect --port явно, user gated -> только `chip-id`
     и `get-security-info` в esptool; отсутствие eFuse write.
A09: network probe без opt-in, для публичного/localhost IP -> reject.
A10: network private IP + opt-in -> только одно соединение,
     никаких HTTP/RPC, отчёт не содержит IP.
A11: subprocess tokens/passwords никогда не передавать в argv
     и не печатать raw log; JSON файл mode 0600.
A12: повторный запуск при занятом lock -> fail closed.
A13: ESP-IDF toolchain absent -> report FAIL, не считать build PASS.
A14: source tree C3 и приложение S3 `main/main.c` не изменять.
A15: безо всех разрешений никаких efuse/Flash writes/Dahua changes.

## Проверки

- Unit tests Python (mock subprocess/socket, без сети/serial),
  AST compilation и соответствие аргументов режимов.
- Реальный безопасный offline прогон на Mac: host runners,
  ESP-IDF `idf.py reconfigure build size`, diff review;
  никаких внешних запросов/устройств.
- Проверить `git diff --check`, отсутствие токенов в изменениях,
  README/STATUS/TASKS/DECISIONS и чистое Git дерево.
- Реальный `inspect-esp` и `probe-dahua` **не выполнять**,
  пока не подтверждены конкретные безопасные цели.


## Amendement N1B0 — 2026-11-03
Изначальное ТЗ фиксировало 19 host runner. После N1B0
явный список расширен до 20 runner; quick включает N1A, N2A, N1B0
(3 scripts) + build. Это контролируемое изменение allowlist,
а не поиск исполняемых файлов через glob.
См. docs/S3_N1B0_SECURITY_POSTURE_VERIFICATION.md.
