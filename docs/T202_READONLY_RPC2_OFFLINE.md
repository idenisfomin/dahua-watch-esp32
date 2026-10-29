# T-202 — RPC2 read-only клиент ESP32-S3: офлайн-подэтап

Дата: 2026-10-29. Локальная ветка: `lab/t202-rpc2-readonly-offline`,
основание: `8690d0e`.

**Статус: реализован код и host-тесты, но нет Dahua HIL, подключения
к сети и аппаратной прошивки нового образа.**

## Источник контракта

Владелец сообщил об успешных запросах к Dahua: двухэтапный
`global.login` с `realm/random/session`, MD5 Default с H1/H2 в
верхнем регистре, чтение `userManager.getUserInfoAll` и
`userManager.getActiveUserInfoAll`, затем `global.logout`.
Реальные санитизированные ответы и firmware устройства не получены.
Контракт по XVR5104C-S2 нельзя автоматически применять к
планируемой NVR2216-I.

## Реализованные компоненты

### RPC2 state machine

`firmware/esp32s3/main/dahua_rpc2_client.c/.h`. На один вызов:
1. CHALLENGE: `global.login` на `/RPC2_Login` с пустым паролем.
   Строгая проверка ID, Default, challenge code 268632079,
   realm/random/session, типов, размеров, дубликатов полей.
2. AUTH: вычисление H2 через Mbed TLS из прежнего модуля;
   второй `global.login`, проверка ID/result и возможной новой
   session. Поддержаны числовая uint32 и ограниченная ASCII-session.
3. READ: строго `userManager.getUserInfoAll` на `/RPC2`.
   Синтаксически корректный ответ ещё **не означает полный список**:
   `validated_complete=0`, статус `DAHUA_RPC2_UNVERIFIED`.
4. CLEANUP: `global.logout`, если получен session ID, даже после
   дальнейшего отказа. Локальные session, challenge, H2, HTTP-буферы
   и временные значения parsed JSON очищаются; при неудаче logout
   данные пользователей не выдаются как пригодные.

Любая ошибка переводит в fail-closed, обнуляет output;
к baseline нельзя применять результаты с недоказанной полнотой.
Нет автоматических повторов, мутаций Dahua, auto-delete и
API активных сеансов (у него должен быть отдельный парсер).

Обмен ограничен запросом 1024 байта и ответом 16 КиБ,
память для ответа выделяется через heap. Структура users_snapshot_t
около 5 КиБ должна размещаться вызывающим кодом **в heap**,
не на коротком стеке `app_main`. Имя пользователя допускает
только 1–63 ASCII символов `A-Z a-z 0-9 _ . -` до согласования
реальных firmware-ответов. Это локальные лимиты, не спецификация Dahua.

### ESP-IDF HTTPS-only транспорт

`firmware/esp32s3/main/dahua_rpc2_https.c/.h`. Адаптер не
вызывается из `app_main` и не устанавливает соединений сам.
Он требует CA PEM, проверяет имя сервера, разрешает только
HTTPS, не следует HTTP redirects и не делает Basic auth/retries.
Фиксированные пути `/RPC2_Login` и `/RPC2`, параметры host/port
проверяются; URL и реквизиты не публикуются.

Сокетный тайм-аут 5000 мс, бюджет полной операции 15000 мс
проверяется между I/O, ответ читается явным циклом по 1024 байта,
лимит размера и status=200 — обязательны. Возможность задержки
внутри одного блокирующего вызова `open/fetch_headers` не исключена,
поэтому бюджет **best effort**, не hard realtime; при реальной
нагрузке нужны watchdog и отдельный сетевой worker.

**На данном тестовом XVR доступ по HTTP в общей сети.**
HTTPS-only клиент к нему не подключён. Не вводился HTTP fallback
и не отключались проверки сертификатов. До реальной авторизации
нужны изоляция/ACL или защищённый транспорт, решение по firmware
и отдельный read-only аккаунт. Наличие рабочего MD5 не делает
HTTP безопасным: возможны MITM и офлайн-подбор пароля.

## Выполненные проверки

- `tests/host/run_rpc2.sh` — 19 позитивных/негативных сценариев:
  виды session, смена ID, неправильные RPC ID, отказы challenge,
  auth, list, logout, overflow, fail-closed и очистка output.
  Дополнительно невалидные аргументы.
- `RPC2_TEST_SANITIZERS=1 tests/host/run_rpc2.sh` —
  AddressSanitizer + UndefinedBehaviorSanitizer.
- `tests/host/run_https_adapter.sh` — mock ESP-IDF: HTTPS/CA,
  неверный hostname, 401/302, превышение ответа, частичные
  передачи, ошибки open/write/read, время и очистка.
- Предыдущие тесты `run_default_auth.sh`,
  `run_snapshot.sh`, `run_wifi_retry.sh`,
  `run.sh` (T104-C) и `run_t104d.sh` (T104-D1).

Все тестовые ответы и credentials вымышлены. Mock не подтверждает
правильность TLS, Dahua API или работоспособность ESP32-S3.

**Фактические проверки 2026-10-29:** host RPC2 (19 сценариев и
неверные аргументы), mock HTTPS (CA, redirects, 401, overflow,
обрывы и timeouts), регрессия MD5/snapshot/Wi-Fi/T104-C/D1 —
всё PASS. RPC2 под AddressSanitizer/UBSan — PASS.
`clang --analyze` двух модулей — 0 замечаний.
ESP-IDF v5.5.6 `idf.py reconfigure` / `build` / `size` — PASS,
объекты двух модулей скомпилированы. Размер диагностической
прошивки — 204720 байт, single-app запас около 80%.
Новые функции **не вызываются из app_main**; в бинарнике
они могут быть исключены линкером, поэтому сборка не является
аппаратным доказательством. HIL с Wi-Fi/TLS/Dahua не проводился.

Официальные API документации ESP-IDF:
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html

## Блокеры и дальнейшие этапы

1. Для текущей DHI-XVR5104C-S2 уточнить firmware и безопасную
   сеть; получить обезличенные read-only fixture с согласия
   владельца. Схема challenge, код ошибки и формат session
   пока подтверждены только сообщением пользователя/C3.
2. Реализовать secure provisioning, Wi-Fi STA/event loop и
   управление временем, индивидуальные секреты, TLS CA/pinning.
   Пока этих функций в S3 нет.
3. Отдельно испытать HTTPS на реальном устройстве, ошибки
   сертификата, отключение сети, временные бюджеты,
   heap/stack и reconnect (T104-D2).
4. Повторить проверку отдельно на целевой DHI-NVR2216-I.
5. Auto-delete не подключать без отдельного разрешения,
   проверок protected accounts и механизма восстановления.

**T-202 остаётся BLOCKED для реальной интеграции**, хотя
офлайн-каркас реализован. C3, Dahua и тестовую S3 не изменяли.
