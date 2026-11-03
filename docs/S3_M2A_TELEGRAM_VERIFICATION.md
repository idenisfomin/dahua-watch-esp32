# S3-M2A — Telegram HTTPS + verified ACK: фактический отчёт и security review

Дата: 2026-11-03.
Ветка: `lab/s3-m2-telegram-ack-contract`.
ТЗ/independent oracle: `525ff55` до реализации;
код `47a1cc9` + safe JSON shape cap `a2c0c54`.

## Фактический код

- `main/s3_telegram_delivery.{c,h}`: строгий токен/числовой
  chat_id (не username), UTF-8 и JSON escaping, ограниченный request,
  проверка полного JSON-ответа Telegram, single-owner orchestration
  с S3-M1. `ack(delivered=true)` вызывается **только** после
  успешного HTTPS callback и проверенного `result.message_id`
  и `result.chat.id`. Некорректные ответы, неправильный chat,
  неполный body и malformed JSON запрещают ACK.
- `main/s3_telegram_https.{c,h}`: ESP-IDF `esp_http_client`
  с фиксированным `api.telegram.org:443`, TLS certificate bundle
  `esp_crt_bundle_attach` и hostname validation. POST only,
  redirects и authorization retries отключены. Создаётся один
  client на вызов, после завершения вызываются close/cleanup.
  Нет встроенных повторов.
- Встроенная строка token идёт только в переданный ESP-IDF
  `/bot<TOKEN>/sendMessage` URL path; **не сохраняется**
  собственным кодом в NVS/Flash, не выводится в журнал.
  SDK владеет временными heap-копиями request path до cleanup;
  полное гарантированное стирание SDK heap не подтверждено.
- Буферы `s3_tg_buffers_t`: 3200+1536 байт, статическая RAM,
  не выделять в 4096-байтном FreeRTOS stack. Response parser
  cJSON может расходовать дополнительный heap; предельный
  response 1536 байт и ограничение nesting до 16,
  structural entries до 96. Строгое бюджетирование
  heap остаётся на аппаратный этап.
- Обработка результата S3-M1 не активирована в `app_main`:
  реальный Dahua parser выдаёт `validated_complete=0`,
  secure provisioning и network-owner ещё не реализованы.

## Тесты, выполненные фактически

| Проверка | Результат |
|---|---|
| `sh firmware/esp32s3/tests/host/run_telegram_m2a.sh` | PASS |
| Bot API ok=true/false, missing/malformed/duplicate/oversized/trailing/escaped NUL/wrong chat | PASS, host |
| 4000 deterministic malformed input fuzz variants с ASan/UBSan | PASS, host |
| UTF-8 negative, 512/513, ASCII controls, escaping, numeric 52-bit chat | PASS, host |
| Встроенный S3-M1 pending -> HTTP error/no ACK -> valid matching ACK | PASS, host |
| HTTPS failure injection: 401, 302, 429, 500, timeout, oversized/chunked, truncation, open/write/read/empty/init/header | PASS, SDK mocks |
| HTTPS CA-bundle, hostname, redirect и auth retries configuration contract | PASS, SDK mocks, НЕ реальный TLS HIL |
| Тест compile fail для DEBUG/VERBOSE SDK `CONFIG_LOG_MAXIMUM_LEVEL=4` | PASS: unsafe compile rejected |
| `clang --analyze`, ASan/UBSan | PASS |
| S3+FR01 host regression runners, включая M2A | 12 PASS, 0 FAIL |
| ESP-IDF v5.5.6 `reconfigure build size` | PASS; 204720 bytes .bin |
| Physical S3 Wi-Fi, Telegram, Dahua | NOT RUN |
| Release-ready secure provisioning / durable outbox / no reboot reconnect | BLOCKED |

После последней изменения JSON allocation cap повторён M2A
ASan/UBSan/Clang и negative build guard: PASS. Финальный
ESP-IDF build после этого патча фиксируется отдельно
в `STATUS.md` только по фактическому запуску.

## Отдельный code/security review (self-review, not external audit)

**P0 BLOCKER:** аппаратно TLS к `api.telegram.org` не
подтверждён. Возможны проблемы времени RTC, root CA,
DNS и доступности Internet. Host mock не доказывает
реальную защиту от MITM.

**P0 BLOCKER:** токен Telegram входит в URL path по
официальной схеме Bot API. При DEBUG ESP-IDF v5.5.6
`esp_http_client.c` логирует HTTP headers/request-line:
возможна утечка токена. В текущем S3 sdkconfig
`CONFIG_LOG_MAXIMUM_LEVEL=3` и встроенный compile
guard запрещает повышение максимального уровня >3.
Это устраняет **найденный DEBUG путь** в обычном
профиле сборки, но не доказывает отсутствие всех
потенциальных путей утечки в иных компонентах,
core dump, сетевых прокси и flash heap. Не использовать
реальный токен до security logging/HIL review.

**P0 BLOCKER:** S3-M1 still requires authenticated
owner approval + verified **complete** Dahua list.
`validated_complete=0` в существующем parser;
самостоятельно устанавливать 1 в production нельзя.

**P1 BLOCKER:** нет real bounded cancel-safe TCP/TLS executor.
HTTPS operation может завершиться после gate revoke;
без actual owner/quiescence proof нельзя передавать
его success как production admission. Код отключён.

**P1 BLOCKER:** без persistent outbox после reset
теряются pending events. Потеря HTTP ACK после
доставки может вызвать повторное сообщение; это
at-least-once по попыткам доставки, не exactly-once.
Нельзя обещать отсутствие дублирования или потери
при power cut.

**P1 limitation:** ESP HTTP synchronous call has
per-operation timeout 5s и проверку monotonic
deadline 15s, но это **не жёсткая гарантия WCET**;
реальные blocking calls могут завершаться позже
планового срока, cancel API не реализован.
Не запускать из event callback.

**P2 limitation:** пока только numeric chat_id, без
`@username`; лимит текста 512 байт и reply 1536
может отклонить действительный большой ответ:
безопасный false negative, нужный для контроля RAM.
Не копировать секреты в динамические логи.

**P2 limitation:** `s3_tg_response_ok` использует
ограниченный cJSON parser, но фактические worst-case
heap/stack не измерены на физической S3.
Plaintext тело с аккаунтом может содержать
контролируемые Dahua bytes; валидируем UTF-8 и
JSON escaping. Не применяем Telegram parse_mode,
чтобы не обрабатывать HTML/Markdown injection.

## Статус

**M2A OFFLINE/BUILD PASS, integration/HIL BLOCKED.**
Завершить durable outbox+power-loss recovery,
authenticated provisioning и настоящую S3 network
owner с Wi-Fi recovery без reboot. После этого
отдельно проверять Telegram с тестовым ботом,
TLS certificate rejection и serial/UART logging.
Никакой код C3 не изменён, физические устройства
не прошивались.

Официальные API:
https://core.telegram.org/bots/api
https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/protocols/esp_http_client.html
