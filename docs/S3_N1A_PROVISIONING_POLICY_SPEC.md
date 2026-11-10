# S3-N1A — модель политики provisioning, до исходного кода

Дата: 2026-11-03. База c2c9279; ветка lab/s3-n1-provisioning-model.
Статус: конкретная **offline** часть N1; НИКОГДА не выдавать за
завершённый Secure Provisioning / физическую авторизацию.

## Подтверждённые ограничения

- ESP-IDF v5.5.6, S3 sdkconfig: CONFIG_SECURE_BOOT, CONFIG_SECURE_FLASH_ENC_ENABLED
  и CONFIG_NVS_ENCRYPTION **не включены**. Нельзя писать реальные
  секреты и объявлять hardware root of trust.
- app_main только PSRAM diagnostics, с сетью ничего не связано.
- В проекте отсутствует authenticated pairing, secret-store и
  проверенный GPIO/корпус. Нельзя открывать plaintext USB/SoftAP.
- В pinned SDK присутствуют NVS secure APIs, но наличие API
  не доказывает защиту реального key partition.
- ESP-IDF wifi_prov_mgr поддерживает secure protocol 1/2,
  однако окончательный выбор transport + security требуется
  проверять под конкретное устройство и threat model.

## Цель и границы

Добавить чистую C11 single-owner, no-heap модель
`s3_provisioning_policy`, обеспечивающую fail-closed transitions
и проверку **несекретного** DeviceConfig v1. Она НЕ генерирует
nonce, не проверяет подпись сама, не хранит токены, не делает
NVS/Wi-Fi/TLS операции. Реальный случай требует отдельно
реализованного криптографического verifier, physical entry,
CSPRNG, authenticated session, encrypted atomic backend, identity
и hardware HIL. Callback в тестах — MOCK, не proof cryptography.

## Интерфейсы / trust boundaries

- Device ID = 16 байт, обязательный непустой; identity storage
  и доказательство устройства пока вне модели.
- maintenance enter: вызывающий код отвечает за реальное
  физически проверенное действие, модель получает булевый
  *hint*, не доказательство физического присутствия.
- session challenge: внешний CSPRNG генерирует 16 байт,
  epoch строго растёт, срок 1..120 секунд; результат
  ephemeral, reboot replay protection требует durable state.
- verifier callback принимает device ID, nonce, epoch, proof
  и длину; если он NULL или false, переход из PAIRING
  недопустим. В host mocks verifier проверяет только fixture.
  Без криптографической реализации нельзя включать runtime.
- после verify() в рамках time window разрешён stage()
  только версии schema=1, generation=current+1, secret
  reference IDs, Dahua host/port, telegram numeric chat ID,
  CA policy REQUIRE_CA. Никаких plaintext secret fields.
- commit требует двух внешних этапов secure write и
  read-back verification, иначе DEGRADED; внешние callbacks
  должны гарантировать атомарность и зашифрованное хранилище
  при production integration. Bool mock — НЕ доказательство.
- только verified successful commit переводит модель в
  ACTIVE. **ACTIVE в модели не является network admission**.
  Реальному N3 owner нужен независимый защищённый startup gate.
- Повторный pairing и ошибка clock/epoch/overflow переводят
  в fail-closed state. Неактивная модель не открывает сеть.

## Состояния

UNPROVISIONED → MAINTENANCE → PAIRING → VALIDATED →
COMMITTING → ACTIVE.
Отдельно: DEGRADED (backend failure), REVOKED (до future
secured backend), FAULT (rollback clock/epoch invariant).
В модели нет автоматической recovery команды для
DEGRADED/FAULT; будущий recovery требует отдельного
authenticated protocol. Вызовы только single owner.

## Независимые критерии перед кодом

N1A-01 Нет verified device ID → init fail, нет ACTIVE.
N1A-02 Нет физического события → maintenance reject.
N1A-03 Nonce пуст/epoch не растёт/clock откат → fail closed.
N1A-04 Нет verifier или плохой proof → не переходить дальше.
N1A-05 Более трёх failed auth → FAULT, без бесконечного brute-force.
N1A-06 Expired window → PAIRING закрывается, no stage/commit.
N1A-07 Config v1 valid, generation строго +1 → validate.
N1A-08 Wrong schema, empty handles, bad host, scheme HTTP,
       invalid chat, port 0, bad CA policy → reject.
N1A-09 Overflow generation/timestamp → fail closed.
N1A-10 Secret-like payload (URL/userinfo/path) в endpoint → reject.
N1A-11 Backend write failure/readback mismatch → DEGRADED,
       current_generation не меняется и ACTIVE недоступен.
N1A-12 Good write+readback mocks → ACTIVE в модели;
       previous generation не принимается на следующем update.
N1A-13 Старый proof другого nonce/epoch отклоняется MOCK verifier.
N1A-14 `app_main` не изменён; никаких секретов, NVS, Flash.
N1A-15 Single-owner model not thread-safe; external verifier
       MUST be side-channel-safe and fail closed; ещё не реализован.
N1A-16 Reboot loses RAM nonce/epoch, durable anti-replay
       BLOCKED до защищённого store.

## Проверки

- Host tests C11 + ASan/UBSan, clang analyzer, boundary/fuzz,
  ESP-IDF v5.5.6 build/size, existing M1/M2A/M2B/FR01 tests.
- code/security review: auth callback misuse, TTL bypass,
  risk of log/dumps, buffer truncation/overflow, concurrency.
- **НЕ** flash/reboot/UART/real Telegram/Dahua/eFuse/NVS; нет
  промышленной активации Secure Provisioning.

Открытая архитектурная задача N1B — supported ESP-IDF
`wifi_prov_mgr` SECURITY_2 over BLE/SoftAP + подтверждение
владельца и защищённая настройка non-Wi-Fi credentials,
NVS Encryption with hardware-protected keys and atomic commit,
durable anti-replay across reboot. Запрет небезопасного
plaintext fallback обязателен.
