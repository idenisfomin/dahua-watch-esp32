# T-202 — read-only авторизация Dahua: безопасный host preflight

Дата: 2026-11-03. **Статус: требования и независимые критерии ДО кода**.

## Цель и доказанная исходная база

Фактический лабораторный регистратор по сообщению владельца — DHI-XVR5104C-S2; целевой DHI-NVR2216-I — другое устройство. В прототипе S3 уже есть `dahua_rpc2_read_users_once()` с Default challenge-response, строгой проверкой JSON/RPC-ID, ограниченным allowlist (global.login, getUserInfoAll, logout), очисткой RAM и результатом `DAHUA_RPC2_UNVERIFIED`. `dahua_rpc2_https_send()` — compile-only TLS-адаптер для ESP-IDF 5.5.6, в `main.c` не вызывается. Прошлые проверки XVR: HTTP/TCP в LAN доступен ранее; публичный и VPN/Tailscale путь до XVR позднее блокировался; поддержка HTTPS, SSL endpoint, сертификат, firmware и реальная полнота списка не подтверждены.

Действующий C3 и рабочая S3 не перепрошиваются. Реальный пароль и ответы пользователя не копируются в Git, ChatGPT, логи, отчёты, аргументы или env. Никаких Dahua POST во время разработки и тестирования.

## Подэтап T202-H1 — готовый host-only диагностический инструмент

Добавить отдельно компилируемую **Mac CLI** для однократной read-only сессии поверх HTTPS, используя **тот же существующий C RPC2 engine** и системный libcurl, без переписывания auth и JSON.

1. **Безопасный запуск:** без точного флага `--allow-live` — только локальный preflight, никаких DNS, TCP, HTTP, RPC или запроса credentials. Сеть нельзя запускать при ошибках аргументов/конфигурации.
2. **Цель:** один статический cert-host (проверяемое hostname или IPv4 SAN), один RFC1918 IPv4 адрес и TCP port 1..65535, переданные локально. Подмену DNS исключить привязкой `CURLOPT_RESOLVE` к указанному IP. Запретить loopback, link-local, public IP, userinfo, scheme/path/query injection; host только строгие ASCII DNS-метки. Никаких прокси/redirect/cookie/fallback, максимум один вызываемый RPC2-сеанс, никаких автоматических повторов.
3. **HTTPS:** обязательный локальный CA PEM file; системный libcurl peer verification ON, host verification ON, minimum TLS 1.2, максимум 5 с на отдельный RPC2 запрос и 3 с на connect; HTTP status только 200, exact bounded body `DAHUA_MAX_RPC_BYTES`. Обход сертификата и HTTP fallback **недоступны**.
4. **Учётные данные:** только локальный терминал Mac, `readpassphrase(..., RPP_REQUIRE_TTY)` для username/password, без argv/env/history/serial/git/log. Если TTY отсутствует — остановить до любого запроса. Обнулить пароли в локальной RAM после вызова.
5. **RPC методы:** текущий allowlist в `dahua_rpc2_read_users_once`, output всегда unverified completeness. В stdout только типизированный статус и число синтаксически валидных записей (без имён), никакие challenge, session или credentials не печатать. Logout по существующему контракту. Результат `UNVERIFIED` нельзя использовать как доказательство полноты, нельзя обновлять baseline или удалять пользователей.
6. **Изоляция:** инструмент никогда не связывать с ESP32 `app_main`; не вызывать shell/curl.exe, не выполнять другие HTTP методы или запросы к Dahua.

## Независимый host test oracle

| ID | Вход | Ожидаемый результат |
| --- | --- | --- |
| H01 | без `--allow-live`, без сетевых реквизитов | `DRY_RUN`, 0 запросов, 0 TTY |
| H02 | неправильный/missing flag | nonzero, 0 запросов |
| H03 | public/loopback/link-local/multicast IP | reject до curl |
| H04 | RFC1918: 10/8, 172.16–31/12, 192.168/16 | accept syntax в `--dry-run`, нет сети |
| H05 | host с `/`, `@`, `:`, `..`, пустым label, длинной меткой/hostname | reject до curl |
| H06 | port 0/65536/garbage/отрицательное число | reject до curl |
| H07 | --allow-live без CA, без cert-name, без ip или port | reject до TTY/network |
| H08 | `--allow-live` без TTY | stop без request |
| H09 | валидный `--dry-run` даже с CA/path | no request; никакого сертификата не отключать |
| H10 | реальный HTTPS с CA и серверным именем, challenge/login/users/logout | только при отдельной готовности защищённого стенда; NOT RUN |
| H11 | недоступный Dahua, expired/wrong CA, wrong password, wrong firmware RPC contract | fail-closed, не принимать baseline; HIL/NET NOT RUN |
| H12 | fake success/частичный JSON/duplicate/out-of-range users | существующие RPC2 regression tests, `validated_complete=0` |
| H13 | без `--allow-live` на Mac с прежними endpoint metadata | отсутствие сетевого действия; не читать сохранённые секреты |

## Приёмка

* Host CLI компилируется на текущем Mac и запускается для H01–H09 только без сети.
* Существующие RPC2/HTTPS/offline regressions, ASan/UBSan и ESP-IDF v5.5.6 compile-only не регрессируют.
* Проверен source diff, секреты, `git diff --check`, отчёт, без USB/Dahua/ESP32 действий.
* **LIVE AUTH** остаётся BLOCKED до появления подтверждённого HTTPS с CA/hostname и доступного локального/защищённого маршрута; если поддерживается только HTTP в общей сети, протокол нельзя использовать как безопасный live-auth. Нужен отдельный изолированный сегмент и явное решение об остаточном MITM риске, без обхода TLS по умолчанию.

## Источники

- Реальный проект: `dahua_rpc2_client.[ch]`, `dahua_rpc2_https.[ch]`, `dahua_default_auth.[ch]`, `docs/T202_READONLY_RPC2_OFFLINE.md`, `docs/DAHUA_COMPATIBILITY_MATRIX.md`.
- Официальный Espressif ESP-IDF HTTP Client v5.5: https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/protocols/esp_http_client.html.
- libcurl официальная документация: https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYPEER.html, https://curl.se/libcurl/c/CURLOPT_SSL_VERIFYHOST.html, https://curl.se/libcurl/c/CURLOPT_RESOLVE.html.
