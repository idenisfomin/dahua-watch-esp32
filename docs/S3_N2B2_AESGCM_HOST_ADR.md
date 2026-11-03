# ADR-S3-N2B2 — изолированный AES-256-GCM checkpoint V2 (host-only)

Дата: 2026-11-03. Статус: **HOST DESIGN ACCEPTED; PRODUCTION BLOCKED**.
Наследует требования `S3_N1B2_N2B2_TECHNICAL_SPEC.md` и независимый
`S3_N1B2_N2B2_TEST_ORACLE.md`.

## 1. Выбор криптографического формата

AES-256-GCM, IV/nonce ровно 96 бит, tag 128 бит (NIST SP 800-38D,
§8 о недопустимости повторения IV+key). Использовать **готовую** реализацию
OpenSSL EVP для host oracle и Mbed TLS из ESP-IDF v5.5.6 для compile-only
адаптера; собственной AES/GHASH нет. Предоставление cryptographic key
вне данного этапа: порт шифрования не читает Wi-Fi/Dahua/Telegram пароли
и не выводит ключи. Все host-ключи исключительно TEST_FAKE.

Wire V2 — experimental и НЕ production-stable ABI:
```
offset bytes field
 0      4   "DG2R"
 4      1   envelope version = 2
 5      1   alg = 1 (AES-256-GCM, 128-bit tag)
 6      1   kind = 1 checkpoint / 2 commit marker
 7      1   physical slot = 0 or 1
 8      4   key_id LE32 (nonzero, external trusted binding)
12     16   device ID (external attested binary ID)
28     16   owner ID (external attested binary ID)
44      8   owner epoch LE64 (nonzero)
52      8   generation LE64 (1..UINT64_MAX-1)
60     12   nonce (unique per key, checkpoint AND marker)
72      4   payload length LE32
76      4   reserved = all zero
80      N   ciphertext (checkpoint: exact N2B1 V1 bytes;
                       marker: fixed 40 byte commitment)
80+N   16   GCM authentication tag
```
Весь 80-байтный header — **AAD**, включая kind, slot, epoch,
device/owner/key, generation, nonce, length и версии. Ни одно поле
не определяет доверенное решение до криптографической аутентификации.
Checkpoint декодируется лишь после успешного GCM tag verification и
сверки epoch/generation N2B1 с аутентифицированным envelope.
Marker payload: checkpoint nonce(12) || tag(16) ||
checkpoint payload length LE32 || generation LE64.
Это привязывает marker к конкретному ciphertext/tag/версии checkpoint.
Оба записи используют тот же AEAD key domain только с **разными nonce**
и аутентифицированным kind. Key separation от иных систем — обязательство
будущего внешнего key provider.

## 2. Nonce и rollback — доказательные границы

AEAD требует **доверенного атомарного `reserve_nonce()`**, гарантирующего
уникальность 96-bit nonce при любом reboot/power-cut, в т.ч. для
повторного sealing после неоднозначной Flash-записи. Предлагаемая
внешняя схема: независимый от откатываемой Flash device-bound
persistent monotonic allocation + key-scoped domain; ни API, ни
встроенный счётчик ЭТОЙ ESP32 в данном репозитории не подтверждены.
Нельзя реализовать его просто из `esp_fill_random`/RAM counter/Flash
metadata. Пока нет реального провайдера — **запрет production seal**.
Host fake counter служит только для демонстрации инвариантов.

`trusted_floor` — отдельный защищённый независимый источник
`(owner_epoch,generation)`. Не допускается брать его из тех же
Flash-слотов. Только если `floor == greatest authenticated committed
generation`, возможно recover. Если есть marker новой generation,
но floor старый, результат BLOCKED (консервативная доступность).
Если floor повысился до G+1, а marker/record не подтверждены —
BLOCKED. Если до marker есть лишь authenticated PREPARED G+1
и floor==G — можно восстановить G. Никакого silent reset пустой очереди.

Ни key, ни nonce provider, ни trusted floor, ни физическая долговечность
записи в этом этапе **не реализуются**. Схема не даёт exactly-once
Telegram. Durable retry budget/ticket ledger отсутствует в N2B1 и
остается самостоятельным P0 перед production.

## 3. Порядок commit и recovery

1. Только по отдельному single-owner host controller с проверенным
   исходным recovered checkpoint и floor G; proposed M1 не публикуется.
2. Кандидат N2B1 owner_epoch, G+1; backup committed G в другом слоте.
   До перезаписи alternate slot очистить и проверить отсутствие **старого
   marker**. Старый unmarked record G-1 разрешается игнорировать при
   recovery, пока authenticated committed G и независимый floor G совпадают.
   Если очистка marker имеет неопределённый исход — BLOCKED.
3. Зарезервировать nonce, seal AES-GCM checkpoint в alternate slot;
   записать PREPARED, прочитать полные байты, проверить точное
   совпадение и криптографический tag (через distinct buffers).
4. Зарезервировать **новый nonce**, seal authenticated marker,
   записать, прочитать и проверить полные байты, marker plaintext
   и его криптографический tag.
5. Продвинуть trusted floor с ожидаемого G до G+1 через отдельный
   источник; повторно прочитать floor. Только тогда host model
   сообщает MODEL_COMMITTED; **это НЕ physical durable receipt**.
6. Сбой/неоднозначность на любом I/O → sticky BLOCKED, никогда
   не повторять seal на том же nonce или ACK автоматически.

При recovery authenticate *каждый* присутствующий record/marker,
сверить exact commitment, установить единственный highest committed
G. Требовать строгого совпадения с внешним floor. Две committed
generation обязаны быть соседними; повреждённый или неожиданный
PREPARED, duplicate generation, marker без record → BLOCKED.
На случай пустого хранилища floor=0 допустим лишь в TEST_FAKE после
явно подтверждённого fresh owner provisioning.

## 4. Границы безопасности

- Имеющиеся `sdkconfig`: Secure Boot/Flash/NVS Encryption OFF.
- Модель хранения — callback port, не реализация NVS, не durable.
- Существующий `app_main` остаётся PSRAM diagnostic; нет вызовов N2B2.
- Ни к Dahua, ни к Telegram, ни к ESP32 и eFuse не обращаться.
- Реальный owner binding, key lifecycle, monotonic nonce+floor,
  partition capacity/wear, power-cut HIL и независимый аудит — P0.
- Исходная спецификация всё ещё требует аналогичного времени
  восстановления и позитивных HIL перед производственным релизом.

## 5. Источники

- NIST SP 800-38D, §8: https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication800-38d.pdf
- BoringSSL AES-256-GCM published test vectors: https://boringssl.googlesource.com/boringssl.git/+/d9ee55a89f9eee0c8febccc1091b4770401407ef/crypto/cipher_extra/test/cipher_tests.txt
- pinned ESP-IDF local header `components/mbedtls/mbedtls/include/mbedtls/gcm.h`.
- `docs/S3_N1B2_N2B2_KEY_FLOOR_ADR.md`, `docs/S3_N1B2_N2B2_TEST_ORACLE.md`.

## 6. Definition of done (host scope)

Published AES-256-GCM known-answer + tamper; record+marker
roundtrip; negative metadata; power-cut at each T0..T7;
uncertain writes and readback; rollback / floor mismatch;
unknown/missing key/nonce; overflow/duplicate and corrupt inputs;
host ASan/UBSan, Clang analyzer; pinned IDF build/size; overall
regression without modifying expected oracle. HIL/release remains BLOCKED.
