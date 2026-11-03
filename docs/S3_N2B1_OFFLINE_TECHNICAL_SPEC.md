# S3-N2B1 — offline canonical checkpoint codec и безопасный M2B ACK bridge

Дата: 2026-11-03. База: 6249ee7, ветка lab/s3-n2b1-codec-offline.
Первоначальный независимый oracle O01–O23 сохранён ДО реализации (коммит 423457f). Сценарии O24–O25 добавлены после начала реализации: O24 — после RED failure, до исправления; O25 — дополнительный граничный тест. Итого 25 сценариев.

## 1. Источники и предмет задачи
PRD FR-06/FR-09; AGENTS.md; SECURITY_PRODUCTION_PLAN.md;
docs/S3_SEVEN_STAGE_EXECUTION_PLAN.md; docs/S3_N2A_CHECKPOINT_TRANSACTION_SPEC.md;
docs/S3_N1B1_N2B0_OFFLINE_SPEC.md; действительные исходники
s3_account_monitor.*, s3_n2_checkpoint.*, s3_n2b_recovery.*,
s3_alert_outbox.* и s3_telegram_delivery.*.

Подтверждено из кода: M1 хранит baseline/candidate, очередь максимум 128,
курсор и next_token; N2A копирует scratch и публикует только после persist=true;
N2B0 выбирает слоты с *внешним* verifier, не имея payload;
M2B сейчас вызывает M1 ACK напрямую. N1 защищённое хранилище НЕ готово.
main/main.c — диагностический офлайн app_main.

## 2. Область / запреты
Разрешено: новая pure C11 сериализация checkpoint и проверки формы,
host-only integration harness M1→N2A→memory mock→M2B callback,
минимальный обратно-совместимый ACK callback в M2B;
host fault injection, ASan/UBSan/Clang, ESP-IDF compile-only, документы, git.
НЕ реализуется: Flash/NVS writer, настоящий MAC/AEAD, аппаратный trusted
anti-rollback floor, хранение retry scheduler state, power-loss HIL,
production app_main, Telegram/Dahua сетевой обмен, удаление учётных записей.
Без отдельного предметного разрешения — НИКАКИХ flash, eFuse, NVS, UART,
reset, сетевых запросов, реальных ключей или hardware security changes.

## 3. Invariants и формат V1
- Состояние single-owner, не использовать большие M1 структуры на task stack.
- Отдельные caller-owned статические input/output buffers. Нет heap/SDK.
- Кодек НЕ проверяет аутентичность/целостность. Он принимает только форму
  и сверяет epoch/generation с параметрами вызывающей стороны. Декодированные
  данные недоверенные до внешней AEAD аутентификации и N2B0 recovery.
- Точное little-endian, не memcpy(struct), без ABI padding, без pointer/secret.
- Заголовок ровно 40 bytes: magic "DGCP" [0:4], version=1 [4],
  approved bit0/other bits=0 [5], zero reserved u16 [6:8],
  owner_epoch u64 [8:16], generation u64 [16:24], next_token u64 [24:32],
  baseline_count u16 [32:34], candidate_count u16 [34:36],
  pending_count u16 [36:38], pending_head u16 [38:40].
- Payload: только активные baseline_users, candidate_users, pending events.
  User = name[32] + group[48] (80B), Alert =
  token(u64 LE) + kind(u8) + name[32] + old_group[48] + new_group[48]
  (137B). Поля строк canonical zero-padded после первого NUL.
  Максимальная длина = 40 + 2*64*80 + 128*137 = 27816 байт.
- Порядок фиксирован: baseline → candidate → pending.
  В wire отсутствуют незанятые ячейки, указатели, секреты и padding.
  Точные границы, reject любой trailing byte, unknown version/flags/reserved.
- encode: generation >0 и < UINT64_MAX, epoch>0, initialized,
  !blocked, next_token>0; approved baseline только validated_complete=1,
  1..64 unique valid users; pending>0 только с полной candidate,
  head < count, tokens строго последовательны и меньше next_token.
  При отсутствии pending candidate.count=0 и pending_head=0;
  unapproved допускается ТОЛЬКО для пустого начального состояния с
  next_token=1.
- Имена допустимы как в M1: ASCII letters/digits/underscore/dash/dot
  и case-insensitive unique. Group не содержит control bytes; NUL обязателен.
  alert kind строго ADDED/REMOVED/CHANGED; ADDED.old_group пусто,
  REMOVED.new_group пусто.
- decode очищает output перед началом и при любом failure. При success
  создаёт каноническое M1-состояние с initialized=true и blocked=false.
  Запрещены частичный publish/продвижение baseline/implicit trust.
- ACK bridge: успешный verified Telegram ACK и io_retired — внешние
  предпосылки; M2B вызывает callback N2A при его наличии;
  callback failure/ambiguous persist => M2B FAULT и без M1 ACK.
  Старый RAM-only путь остаётся для совместимости host tests; он
  не является допустимым production-путём. Повторная доставка возможна.

## 4. Независимая матрица ожидаемых результатов (oracle до кода)

| ID | Вход/сбой | Обязательный результат |
| --- | --- | --- |
| O01 | Пустой initial, epoch=1/gen=1 | Ровно 40B, golden LE header, deterministic |
| O02 | Baseline approve | Round-trip, case-accurate names/groups |
| O03 | 2 pending, ACK первого | Candidate/baseline/head/tokens сохраняются |
| O04 | ACK последнего | Новая baseline; candidate и pending очищены |
| O05 | Разные zero-padding в памяти source | Идентичные wire bytes |
| O06 | 0..len-1 truncated input | Reject, destination cleared |
| O07 | Extra byte, wrong magic/version/flags/reserved | Reject |
| O08 | Invalid epoch/gen, mismatch against expected | Reject |
| O09 | Счётчики >64/128 или head>=count | Reject |
| O10 | Malformed name/group, no NUL, duplicate case variant | Reject |
| O11 | Tampered nonzero canonical padding | Reject |
| O12 | Token zero, duplicate, gap, >=next_token, invalid kind | Reject |
| O13 | Unapproved with baseline/pending or next_token!=1 | Reject |
| O14 | Missing/invalid candidate while pending | Reject |
| O15 | Buffer capacity one byte too small | Reject; no OOB |
| O16 | Invalid monitor input, null pointers | Reject; no memory corruption |
| O17 | 2000 deterministic corruption mutations | No UB/heap; reject malformed |
| O18 | N2A persist mock failure / ambiguous success | No live advance, sticky blocked |
| O19 | M2B ACK via N2A callback: success | Publish только после mock persist |
| O20 | M2B ACK via N2A callback: failed persistence | M2B FAULT, pending unchanged |
| O21 | Stale ticket/no io_retired/revoked | No ACK callback and no baseline advance |
| O22 | Existing M1/N2A/M2B/N2B0 tests | Regression PASS; main.c untouched |
| O23 | Build ESP-IDF S3 and static analyzer | Compile PASS; no HIL claim |
| O24 | ACK callback возвращает true без продвижения головы M1 | FAULT, no false success (RED зафиксирован до исправления) |
| O25 | Полностью заполненные 64+64 пользователей / 128 событий | Ровно 27816 bytes, bounded encode/decode |

Отдельно: corrupt bytes, даже прошедшие shape decoder, НЕ считаются
authentic без AEAD; отсутствие MAC/Flash и retry-state является P0 release blocker.
Это тестовый oracle поведения ПО, не доказательство защиты данных.

## 5. Acceptance gates
HOST: O01–O22 + ASan/UBSan/Clang Analyzer + полные регрессии.
BUILD: ESP-IDF v5.5.6 ESP32-S3 build/size без подключения codec
к app_main; object может включаться в component compile-only.
HIL: NOT RUN (требуются согласованные отдельная S3, защищённый store,
проверка питания и аппаратное авторство).
PRODUCTION: BLOCKED до N1, криптографического N2B2, serializable
scheduler retry state, независимого security review и HIL.

## 6. Отчётность
Зафиксировать изменения/команды/точные результаты и негативные сценарии
в docs/S3_N2B1_OFFLINE_VERIFICATION.md, STATUS.md, TASKS.md, DECISIONS.md.
Никогда не объявлять durable/verified encryption по memory mock или build.
