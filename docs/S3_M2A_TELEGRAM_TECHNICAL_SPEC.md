# S3-M2A — Telegram sendMessage ACK и HTTPS adapter (ТЗ до реализации)

Дата: 2026-11-03. Основа: S3-M1 commit `04c2be2`.
Только отдельная ветка; C3, физическая S3, Wi-Fi, Dahua и Flash
не затрагиваются.

## Проверенные внешние контракты

- Официальный Bot API `https://core.telegram.org/bots/api`:
  вызов `sendMessage` по HTTPS `/bot<TOKEN>/sendMessage`;
  успешный API ответ содержит `ok: true` и объект `result`
  (Message). Класс успешного ответа HTTP 200 сам по себе
  не считается ACK. `chat_id` допускает числовое значение;
  в M2A поддерживаем только числовой chat_id до 52 бит.
- ESP-IDF v5.5.6: `esp_http_client` с `crt_bundle_attach` и
  проверкой hostname; текущий `sdkconfig` уже включает
  `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y`. Никакого
  `skip_cert_common_name_check=true`, insecure fallback или
  изменения security settings.
- Telegram Bot API token находится в URL path по спецификации;
  это риск SDK/HTTP/прокси логов. Никаких token/URL/body
  в собственных логах/отчётах, runtime надо отдельно аудировать
  на возможные SDK verbose logs. Не хранить token в Git/NVS/Flash.

## Архитектура

1. Чистый C11 codec/response-verifier и orchestration через
   внедрённый `post` callback, с фиксированными длинами
   и предоставленными вызывающим модулем буферами.
2. Token 1–128 URL-safe ASCII, ровно один двоеточие;
   номер chat ID: signed decimal, целое, не 0, abs <= 2^52.
   Отправляем только plaintext, без parse_mode.
3. Текст: корректный UTF-8 (без overlong, surrogate,
   > U+10FFFF и NUL), 1–512 байт, JSON escaping
   (quotes, slash, C0) без динамической памяти.
   Ограничить request до 3200 bytes, reply до 1536 bytes.
4. HTTPS-transport: только `api.telegram.org:443`, TLS
   hostname verification и встроенный CA bundle; HTTPS
   метод POST, disable redirect, disable auth retries,
   no keep-alive, timeout 5s на I/O; общий monotonic
   budget 15s. Header Content-Type application/json;
   response HTTP status == 200, complete data, ≤1536 bytes.
   Ошибки => очищенные response bytes, no ACK.
5. ACK validator: 1 `ok` boolean `true`, 1 `result`
   object, 1 целочисленный положительный `message_id`,
   1 `chat.id` целое, совпадает с запрошенным numeric chat ID.
   Отвергать JSON trailing garbage, duplicate trusted keys,
   oversized, embedded NUL, некорректные типы и false.
6. Adapter M2A не создаёт Wi-Fi, не использует Dahua, не
   вызывается из `app_main`. Основной S3-M1
   `s3_account_monitor_ack()` не включать напрямую:
   сначала сделать безопасную orchestration функцию,
   подтверждающую только выбранное pending событие
   после успешного транспорта+проверки ответа.
7. Без durable outbox возможен lost alert на reboot;
   без ownership/cancel может возникнуть late completion
   после network revoke; это release blockers.

## Независимый oracle

- HTTP 200 + ok=true, message_id positive, matching chat.id
  => accepted; все прочие исходы => no ACK.
- HTTP 401/403/429/500, redirect, oversized, truncated,
  timeout, partial writes, failed TLS/CA => no ACK.
- JSON false/null/string/number/missing result, duplicate ok
  или result, missing/wrong chat.id, trailing bytes,
  JSON escaped NUL => rejected.
- Некорректный UTF-8, newline, quotes, control code,
  slash in token, malformed chat, bounds 512/513
  => deterministic accept/reject and correct escaping.
- Синтетические операции M1: failed/malformed reply leaves
  pending token and baseline intact; true validated response
  ACKs precisely one corresponding token.
- Host ASan/UBSan/Clang analyzer, SDK mock failures,
  pinned ESP-IDF reconfigure/build/size; S3 M1/legacy
  regressions and Git/C3 isolation.
- Физическая S3, Wi-Fi, Dahua/Telegram: NOT RUN.
  Telegram API sender не доказывает сообщение прочитано;
  отправка может пройти на сервере, а ACK потеряться,
  тогда повтор создаст дубль (at-least-once, не exactly-once).
