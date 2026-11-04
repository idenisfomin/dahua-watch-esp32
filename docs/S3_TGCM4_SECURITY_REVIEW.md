# TGCM4 — отдельный security review
Дата: 2026-11-04. Самопроверка отдельным проходом тем же исполнителем,
не внешний аудит и не аппаратная аттестация.

## Проверено по исходникам и fault injection
- P0 FIX: TGCM2 flags/partition preflight не доказывал encrypted init.
  IDF v5.5.6 nvs_partition_manager.cpp secure_init_partition возвращает
  OK, когда storage уже зарегистрировано. N1B1 теперь отзывает marker,
  проверяет key purpose/read/write/purpose-write protection, выводит ключи
  только из existing HMAC provider, deinit перед secure init и открывает
  marker лишь после успешного cleanup. Failure на каждой стадии запрещает
  gate. Public marker не является аппаратной аттестацией.
- P0 FIX: service проверял hardware gate только при prepare. Добавлены
  проверки poll/fetch/post/cursor/pause/network admission. Тест: gate
  потерян после prepare => zero fetch/send/pause/commit, ready очищен.
- P1 FIX: durable pause storage отсутствовал. Новый bound stopped-only
  record; no resume, повреждение не перезаписывается, exact readback.
  Synthetic worker integration подтверждает apply-stop -> persist ->
  verified reply -> cursor. Запись не заменяет реальный safety controller.
- Token не публикуется из recovery до owner/cursor/pause validation.
  На любом отказе output очищен, stopped=true, boot ничего не пишет.
- Bounded session: fixed 112-byte transcript, max3 attempts, 120s, clock
  rollback/overflow/cancel/replay. Constant-time tag compare, scratch wipe.
  RFC4231 проверяет CommonCrypto host backend; ESP HMAC только SDK
  compile+mock contract, НЕ реальное hardware crypto испытание.
- Нет heap allocations в новом auth/recovery core. SDK NVS/provider
  allocation failures возвращаются, producer/task/concurrency не добавлены.
  Single-owner — обязательное ограничение; parallel init/deinit запрещены.
- TLS handlers и cursor order сохранены; новые HTTP endpoints отсутствуют.
  app_main/main.c, security configuration и partition layout не изменены.

## P0 BLOCKED — обязательства до production
1. Physical BOOT wiring/press verifier и entropy source не проверены.
   supplied physical flag/nonce/hash/expected binding — внешние доверенные
   входы, НЕ доказательства сами по себе. Begin после cancel/reboot требует
   нового внешнего physical admission. Coordinator пока отсутствует.
2. Secure Boot/Flash/NVS on-device OFF/NOT RUN. Key provisioning и
   read/write-protection наблюдение на физической плате не проводились.
3. XTS/NVS CRC не аутентифицируют историю состояния и не защищают от
   полного rollback Flash. Trusted generation floor и authenticated state
   backend отсутствуют. Запрет release сохраняется, не замаскирован boolean.
4. Owner/cursor/pause — три отдельных ключа. Partial commit безопасно
   блокируется, но unattended repair/rotation не реализован. Никакого
   auto-erase или реконструкции missing cursor из Telegram max ID.
5. Recovery output.stopped=true — policy state, не измеренное отсутствие
   in-flight Dahua delete. Настоящий stop/drain safety controller отсутствует.
6. Enrollment transport должен защищать token от перехвата. Сам HMAC proof
   не шифрует USB transport и не подтверждает Telegram account. Доверенный
   локальный Mac/cable + physical setup — требование лабораторного профиля;
   для недоверенного USB нужен отдельно спроектированный secure channel.
7. FR-01 epoch callbacks не доказывают TCP/TLS retirement; no-reboot
   recovery/HIL не выполнены. Pending network operation не отменяется
   storage gate автоматически. До cancellation-safe owner app_main OFF.
8. Legacy s3_tg_service_prepare принимает borrowed token по прежнему
   контракту. Future coordinator обязан сначала s3_tg_recover, затем
   построить config только из проверенного output, управлять wipe/lifetime.
   Этот coordinator НЕ реализован и service не получает production допуск.
9. Failed persistence может физически успеть сохранить данные. После
   ошибки нет ACK/offset; после reboot — чтение полного набора и BLOCKED
   при расхождении. Power-cut/NVS wear остаются HIL.

## Тестовые исправления без ослабления безопасности
- Включение старого test main как regression function потребовало явного
  return 0 (Clang -Werror); проверки сохранены.
- Новый runner увеличил строгий allowlist 29 -> 30: Python test обновлён
  с проверкой наличия конкретного run_tg_recovery.sh. Ни security gate,
  ни sanitizer, ни negative assertion не отключены.
- Fake NVS дополнен write-before-error; это важно, поскольку настоящий
  nvs_set_blob может изменить Flash до nvs_commit.
