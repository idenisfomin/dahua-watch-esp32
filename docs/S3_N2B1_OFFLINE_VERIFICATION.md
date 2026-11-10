# S3-N2B1 — offline checkpoint codec и M2B→N2A ACK gate: evidence

Дата: 2026-11-03. Ветка: lab/s3-n2b1-codec-offline.
Исходный HEAD до работ: 6249ee7. ТЗ + независимый oracle + execution
prompt заранее зафиксированы коммитом 423457f.
ТЗ: docs/S3_N2B1_OFFLINE_TECHNICAL_SPEC.md.
Исполнительный prompt: docs/S3_N2B1_EXECUTION_PROMPT.md.
Эта работа НЕ является production release.

## 1. Реализовано
- Pure C11 codec: firmware/esp32s3/main/s3_n2b1_codec.{h,c}.
  ABI-independent V1 LE header (40 bytes), canonical zero-padded name/group,
  только активные baseline/candidate/pending, cursor, owner epoch, generation,
  next_token. Верхняя граница 27816 bytes; no heap; scratch decode clear on error.
- Проверки count/shape/case-insensitive duplicate accounts, invalid enum,
  malformed strings, padding, token order/gaps и complete snapshots.
- В s3_alert_outbox добавлен *опциональный* на legacy-host уровне callback
  для persist-before-M1-ACK, прокидываемый в N2A; failure вызывает sticky FAULT.
  Дополнительный postcondition: callback success без изменения head => FAULT.
- Host integration N2A->codec->memory mock + M2B ACK callback.
  Возможная фиксация записи при потерянном receipt остаётся ambiguous:
  без recovery не повторять и не двигать live baseline.
- В CMake включена compile-only компиляция codec; main/main.c не изменён.
  Новый runner добавлен в explicit offline allowlist autopilot.
- Данные wire могут содержать имена аккаунтов, поэтому НЕЛЬЗЯ писать их
  в незащищённую NVS/логи. MAC/AEAD пока не реализованы.

## 2. Проверки, выполненные на Mac

| Проверка | Фактический результат |
| --- | --- |
| sh firmware/esp32s3/tests/host/run_n2b1_codec.sh | PASS; ASan/UBSan; Clang Static Analyzer codec + outbox |
| O01–O16 baseline/pending/ACK, malformed/overflow/bounds | PASS (host-only) |
| O17: 2000 bit flips | 1845 rejected, 155 shape-valid but UNAUTHENTICATED |
| O18–O21 mock failure, ambiguity, revoke, stale ticket | PASS |
| O24 callback falsely returns true without consuming M1 | PASS после исправления (описание RED ниже) |
| O25 full 64+64 users + 128 alerts | PASS; exactly 27816-byte checkpoint |
| sh firmware/esp32s3/tests/host/run_alert_outbox.sh | PASS, включая 65536 независимых комбинаций |
| /usr/bin/python3 -m unittest discover -s tools -p test_s3_autopilot.py | 19/19 PASS |
| python3 tools/s3_autopilot.py --mode offline --allow-dirty | 22 host scripts + 1 ESP-IDF build = 23/23 PASS |
| git diff --check | PASS перед отчётом; окончательно перепроверить перед commit |
| ESP-IDF v5.5.6 build/size | PASS; diagnostic firmware 204720 bytes |
| Physical power-cut, reboot, Flash/NVS, eFuse, Wi-Fi/Dahua/Telegram | NOT RUN |

Итоговый JSON evidence (локальный файл, исключён из Git):
build/s3-autopilot/report-20261103T151151Z-2785.json
Overall: PASS, 23 checks, 0 FAIL, hardware_hil=NOT_RUN.
Firmware SHA256:
e6eb944248cf31147f07282f33ca3e3b52b08d7b39a78a36df8a47274d22aaab.
Команда сборки выполнялась через pinned ESP-IDF v5.5.6 export среды
и idf.py -DIDF_TARGET=esp32s3 reconfigure build size.
Бинарник собран, НЕ прошивался.

## 3. Дефект найден и исправлен по тесту RED→GREEN
Негативный тест O24 с callback, ошибочно возвращающим true и не
меняющим M1, сначала дал exit 134 / assertion failure.
Root cause: M2B доверял результату callback, не проверяя реальный
переход head. Исправлено: после успешного callback M2B проверяет
состояние M1 и продвижение head; отсутствие продвижения => FAULT.
После исправления новый runner и существующий outbox runner PASS;
полный autopilot повторён на окончательном коде: 23/23 PASS.
Это структурное подтверждение перехода RAM, НЕ доказательство
authenticated persistence.

## 4. Самопроверка безопасности (НЕ независимый аудит)
P0 / BLOCKER:
1. Кодек не обеспечивает integrity, confidentiality, origin authentication:
   155 из 2000 bit flips прошли shape-check. Crypto verification MUST be external.
2. Нет защищённого реального NVS/Flash backend, power-loss atomicity,
   commit marker authentication и доверенного anti-rollback floor.
3. M2B retry budget, in-flight ambiguity и ticket/epoch не сериализуются.
   После reboot retry-состояние нельзя просто сбрасывать/считать безопасным.
4. Legacy M2B direct M1 ACK и direct Telegram delivery M1 ACK существуют
   для старых RAM-only tests. Никакой production pipeline не подключён.
   Перед production нужен single-owner N2A-only ACK и запрет обходных API.
5. ESP32-S3 security flags (Secure Boot, Flash, NVS Encryption) OFF,
   owner/device identity, signed OTA и hardware root of trust НЕ доказаны.

P1 / RESOURCE & AVAILABILITY:
- Wire до 27816 B + несколько статических экземпляров M1;
  FreeRTOS stack/heap/PSRAM budget под сетью на S3 не измерен.
- Flash write endurance/commit frequency не оценены.
- Bot API exactly-once не гарантируется; ACK на сервере при локальном
  ambiguous commit может привести к дублированию сообщения.
- Текущий FR-01 Wi-Fi adapter не доказал recovery without reboot.

## 5. Isolation и заключение
C3 прототип, S3 app_main, sdkconfig и текущая partition table не изменялись.
Никаких операций с устройствами, сетью клиентов, Dahua accounts, eFuse,
Flash/NVS, USB/UART, реальными секретами или Telegram выполнено не было.
Ни build PASS, ни mock persist не означают secure durable outbox.

Статус: S3-N2B1 HOST+BUILD PASS; S3-N2DURABLE BLOCKED.
Следующий независимый этап: N1B2 owner identity/key-store + N2B2
authenticated encrypted two-slot backend и защищённый generation floor,
сначала offline, потом только отдельно разрешённый HIL. Не включать
production N3/N4/N5 без своих gates.
