# Dahua Guard C3 — план защищённой клиентской версии

Статус: проектирование. Текущая Arduino-прошивка не соответствует этому профилю безопасности.
ОПАСНО: не включать Secure Boot/Flash Encryption/eFuse на действующей плате без резервной
прошивки, проверки возможности восстановления и отдельного разрешения владельца.

## Задача

Устройство в LAN клиента опрашивает Dahua, сверяет список пользователей с allowlist,
уведомляет владельца через Telegram, опционально удаляет неизвестные аккаунты.
Сеть клиента считается потенциально недоверенной; физический доступ к плате тоже учитывается.
Устройство не должно быть доступно через интернет по входящим портам.

## Проверенные уязвимые места прототипа

- Arduino Preferences хранит пароль Dahua, пароль Wi-Fi и Telegram token в обычной NVS.
- Dahua RPC2: http://LAN:8088; пароль через challenge-response, но RPC-сессия/команды
  идут без TLS, поэтому защита от активного перехвата в LAN не обеспечена.
- Открытый текстовый USB Serial CLI позволяет тому, кто физически подключился к плате,
  менять конфигурацию и вносить аккаунты в разрешённый список.
- Arduino-сборка не имеет проверенного Secure Boot, Flash Encryption, NVS Encryption
  и подписанного OTA. Нет антиотката версий.
- Отдельной политики защиты от компрометации других клиентов нет.
- Фоновая очередь Telegram ограничена и не является гарантированным журналом аудита.

## Архитектура клиентской версии

ESP-IDF (стабильный релиз, фиксированный tag/commit, контролируемые зависимости).
Уникальные идентификатор устройства и секреты на каждый экземпляр.
Аппаратный Secure Boot v2 (ESP32-C3 rev>=v0.3), Flash Encryption release-mode
с уникальным аппаратным eFuse ключом; NVS Encryption (HMAC/eFuse либо защищённый
NVS key partition) для паролей и токенов.
Не сохранять секреты в прошивке, исходниках, логах, core dump, бэкапах или облачном Git.

Подпись прошивок RSA-PSS v2; ключ подписи не выдаётся клиентам и не хранится на плате.
HTTPS OTA только по исходящему TLS с проверкой цепочки/имени и подписи,
отдельные ota_0/ota_1 с rollback, после проверки испытаний anti-rollback.
Учесть разделы Flash 4MB и размер прошивки в 1.1–1.2MB.
Процедура восстановления до прожига eFuse; после — только документированные пути.

Локальный сервис:
- без HTTP/Telnet/SSH/MQTT серверов на ESP32, без UPnP, NAT проброса и веб-конфигуратора;
- BLE/AP настройки только в физически активированном режиме обслуживания, с
  аутентифицированным pairing и коротким тайм-аутом; после настройки выключить;
- USB Serial конфигурация только на заводе/в физическом maintenance mode, после производства
  выключить команды, позволяющие менять токены/allowlist/auto-delete;
- журнал содержит только метаданные, но никогда не секреты.

Связь:
- сначала проверить наличие и качество HTTPS на Dahua с верификацией сертификата;
- если Dahua RPC2 доступен только по HTTP: выделенный доверенный VLAN/SSID, ACL
  (ESP32 -> Dahua только TCP 8088, ESP32 -> DNS/NTP/Telegram через интернет),
  запрет клиент-клиент и доступ к ESP32 из внешних VLAN; исключить гостей;
- ESP32 не использует Dahua P2P; принудительно не открывать Dahua в интернет;
- Telegram по TLS 1.2+ с проверкой hostname CA bundle и обновлением корней;
  токен отдельного бота для каждого клиента, не один общий токен на всех.

Управление:
- при первой активации обнаружить все существующие аккаунты и потребовать от владельца
  явного подтверждения списка разрешённых; system/admin защищены от автоудаления;
- режим мониторинга активен по умолчанию, автоудаление — только после проверки API,
  Telegram и списка разрешённых аккаунтов;
- повторное чтение списка до удаления и после удаления, строгая проверка ответа;
- ограничение повторных попыток, защита от перегрузки и массового ошибочного удаления;
- отправка уведомлений о событиях и недоступности Dahua, батарее/питании, ошибках TLS,
  неполучении журналов; alert queue с ограничением и wear-aware хранением;
- никогда не сохранять в облаке Dahua admin password;
- желательно отдельная Dahua учётная запись с минимальными правами для чтения/удаления,
  если модель/прошивка это поддерживает. Иначе полный admin остаётся остаточным риском.

## Чек-лист внедрения

1. Тестовое устройство без ключей клиентов: перенос проекта из Arduino в ESP-IDF,
   доступ к Dahua, Telegram, негативные тесты и проверки алертов.
2. Безопасная конфигурация и NVS encryption (проверка чтения дампа Flash).
3. Проверка HTTPS Dahua/сегментации сети.
4. Производственный provisioning: ключи per-device, пароль/токен per-customer,
   проверка ACL и подтверждённый allowlist.
5. На отдельном жертвенном образце: eFuse/Secure Boot/Flash Encryption в release-mode,
   тест физического чтения, подмены прошивки, отключения питания, восстановления OTA.
6. Подписанные OTA, проверка anti-rollback, хранение ключа подписи отдельно.
7. Тесты отказов (потеря Wi-Fi/Internet/Dahua, токен отозван, нагрузка, таймауты),
   тесты LAN MITM, сканирование служб, прошивка с неправильной подписью.
8. Только после прохождения испытаний включать защиту на клиентских устройствах.
9. Документ клиенту: не открывать сетевые порты, обновлять Dahua, отключить P2P,
   резервное питание, индивидуальные бот и пароль, процедура отзыва доступа.

## Ограничения, которые нельзя скрывать

Шифрование хранения и Secure Boot НЕ защищают трафик Dahua по HTTP.
Устройства на общей недоверенной L2-сети могут перехватывать/подменять сессии RPC2.
VLAN/ACL уменьшает риск, но не даёт end-to-end криптографической защиты.
Ни одна автономная ESP32 не может гарантировать обнаружение всех действий Dahua,
если тот не фиксирует часть действий либо атакующий уже имеет права admin.

## Источники

https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/security/secure-boot-v2.html
https://docs.espressif.com/projects/esp-idf/en/latest/esp32c3/security/flash-encryption.html
https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/storage/storage-security.html
https://docs.espressif.com/projects/esp-idf/en/latest/esp32c3/security/host-based-security-workflows.html
https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/protocols/esp_tls.html

## Применимость к S3 / TGCM4 (2026-11-04)

Основной текст выше исторически для C3: rev>=0.3/Flash4MB/Arduino не
переносить на ESP32-S3-N16R8. FR-11 в PRD определяет автономное удаление
как основную цель после однократной безопасной настройки, без согласования
каждого удаления в Telegram; текущий production gate закрыт.

TGCM4 требует SBv2 + Flash Encryption release + HMAC NVS и подтверждённый
protected initialization lifecycle. Enrollment HMAC key отдельный от
NVS HMAC и Flash key, existing-only, purpose/read/write locks. Не генерируется
и не записывается новым кодом. XTS/CRC не AEAD/anti-rollback: independent
floor/authenticated state остаются P0. Physical BOOT/entropy/secure enrollment
transport и recovery на hardware не проверены. Нет plaintext fallback.
Реальные security features не включены, NVS keys не provisioned.
[Review](docs/S3_TGCM4_SECURITY_REVIEW.md),
[отдельный hardware approval plan](docs/S3_TGCM4_HIL_PLAN.md).

## S3 hardware audit уточнения — 2026-11-05

Предыдущие записи OFF относятся к source config/историческим observations;
текущие eFuse в SEC-ROM-A1 НЕ читались. ROM read-only требует отдельного
разрешения: остановка приложения/reset/open и volatile tool effects.
Не использовать nvs_flash_init для диагностики: HMAC схема SDK может
автоматически provision отсутствующий eFuse key. Existing-only code также
нельзя выполнять без разрешения на NVS maintenance.

До SB default RD_DIS lock необходимо спланировать FE/HMAC secret keys и
их read-protection. SB public-key digest, в отличие от секретных ключей,
должен оставаться readable. Всего6 key slots: XTS256+два HMAC+три SB
public digests требуют7 и одновременно не помещаются. Factory manifest
должен учитывать ротацию, signing-key custody и реальный recovery path.
Это уточнение требований, не разрешение burn/flash и не выполненное HIL.
[Аудит](docs/S3_SECURITY_ROM_AUDIT_VERIFICATION_20261105.md),
[план](docs/S3_SECURITY_ROM_DIAGNOSTIC_PLAN_20261105.md).

## TGCM5 — статический кандидат (2026-11-05)

Добавлен только офлайн-профиль profiles/tgcm5/production-intent.json
и таблица profiles/tgcm5/partitions.candidate.csv; включения security
и разрешений на действия с устройством нет. XTS128 + два HMAC +
три SB digest требуют все 6 теоретических блоков; KEY_PURPOSE=USER
не доказывает их свободу. Для отдельного AEAD trust key резерва нет.
Production BLOCKED. Структурно корректная OTA-разметка не доказывает
безопасный запуск, первичное шифрование, подписанный OTA, recovery
или защиту owner/cursor/pause от отката. До записи нужны отдельные
разрешения, factory manifest и воспроизводимые аппаратные проверки.

## TGCM6 — factory manifest и anti-rollback state (2026-11-05)

Создан только offline-шаблон key roles; физических eFuse индексов,
ключей, доказательства пустоты, команд burn и разрешений нет.
Модель сравнения Telegram state generation с mock independent floor
всегда возвращает STOPPED. Откат одновременно Flash и floor без
доверенного независимого источника не обнаруживается.
SECURE_VERSION относится к firmware, не к owner/cursor/pause.
Внешний аппаратный источник пока не выбран. Production BLOCKED.
[ADR](docs/S3_TGCM6_FLOOR_RECOVERY_ADR.md).

## TGCM10 — mock receipt binding, не security release (2026-11-05)

HMAC-SHA256 связывание snapshot digest, generation, mock floor,
synthetic device/witness и challenge проверяется только Python host.
Отсутствует аппаратно аутентифицированный independent monotonic
source и защищённая операция counter+snapshot binding.
Повтор старого корректного tuple возможен в модели, поэтому
MODEL_MATCH остаётся STOPPED/RELEASE_BLOCKED. Security eFuse,
подпись OTA, FLASH/NVS encryption и auto-delete не активированы.
[Результаты](docs/S3_TGCM10_VERIFICATION_20261105.md).
