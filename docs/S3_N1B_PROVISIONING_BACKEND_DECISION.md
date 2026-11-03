# S3-N1B — выбор защищённого pairing/storage: исследование перед интеграцией

Дата: 2026-11-03. **Decision record (не реализация).**
Ветка lab/s3-n1-provisioning-model. N1A policy host-модель
не даёт физической идентификации владельца, CSPRNG,
криптографического verifier или защищённого key store.

## Проверенные факты репозитория и SDK

- Установленный ESP-IDF `v5.5.6` имеет `nvs_flash_secure_init`,
  `nvs_flash_generate_keys` и интерфейсы security scheme
  в `components/nvs_flash/include/nvs_flash.h`.
- В фактическом `firmware/esp32s3/sdkconfig`:
  `# CONFIG_NVS_ENCRYPTION is not set`,
  `# CONFIG_SECURE_BOOT is not set`,
  `# CONFIG_SECURE_FLASH_ENC_ENABLED is not set`.
- ESP-IDF v5.5.6 provisioning component поддерживает
  `WIFI_PROV_SECURITY_2` c SRP6a и AES-GCM.
  Это поддерживаемый механизм для защищённого Wi-Fi pairing,
  но его применимость к пользовательским Dahua/Telegram
  credentials требует отдельного проектирования app endpoints
  и авторизованной установки owner identity.
- `app_main` диагностический, Bluetooth/SoftAP/USB pairing
  на S3 не активны. GPIO button и корпус не подтверждены.

## Сравнение вариантов

| Вариант | Удобство | Риски / недоказанное |
| --- | --- | --- |
| BLE + Espressif wifi_prov_mgr Security 2 | Нет открытого Wi-Fi сервиса, готовый SDK handshake | Проверить BLE Kconfig/PSRAM/RAM, on-device physical gate, SRP setup, client tool, ownership |
| SoftAP + Security 2 | Простая установка через телефон | Дополнительный WLAN/AP attack surface; запрет security0; AP lifecycle и Wi-Fi переходы требуют HIL |
| USB + собственный защищённый протокол | Не требует BLE/SoftAP | Нельзя считать USB аутентификацией; создание своего криптографического протокола не рекомендуется |
| Заводское offline provisioning | Сильный provisioning control | Требует per-device identity, ключи, custody, производственный процесс и recovery |

**Решение пока условное:** предпочесть оценку
стандартного `wifi_prov_mgr` Security 2 с коротким
физически инициированным окном и проверкой владельца
для Wi-Fi. Для остальных секретов определить
authenticated encrypted application endpoint на уже
установленном protocomm secure session. Не утверждать,
что SDK делает это автоматически. Выбор транспорта
BLE/SoftAP/USB остаётся BLOCKED до HIL и owner UX.

## Storage backend gate

1. Проверить ESP32-S3 flash partition schema, factory/OTA
   и NVS/nvs_keys partition для текущего чипа. Сейчас
   single-app partition table: secure NVS не сконфигурирован.
2. Рассмотреть NVS Encryption с hardware-protected
   key source; Flash Encryption и Secure Boot отдельно.
   Защита физического чтения Flash без настроенных
   ключей и eFuse не существует.
3. Конкретный путь создания/хранения ключа, запись nvs_keys
   и eFuse — **отдельные опасные операции**. Нельзя
   запускать автоматически на рабочем экземпляре.
4. Написать offline N1B backend-интерфейс и inject failure
   tests сначала без ключей и Flash; при любой ошибке
   initialization/key read/decryption -> no network admission.
5. Не выбирать silent fallback к `nvs_flash_init()`
   при выключенном `CONFIG_NVS_ENCRYPTION` для хранения
   реальных Telegram/Dahua/Wi-Fi credentials.
6. Подтвердить authenticated provenance владельца, device
   identity, CSPRNG, anti-replay across reboot,
   rollback/erase recovery. Не использовать только RAM epoch.

## Независимые release-gates

- HOST: правильное pairing challenge/TTL/auth, replay,
  readback/commit, отказ без криптографического verifier;
  N1A host PASS **не** проходит этот gate.
- BUILD: точные SDK APIs/partitions, без token в образе,
  CONFIG-NVS-encryption checked at runtime/boot.
- HIL: выделенная S3, physical presence, проверенные
  ключи и защищённый dump, owner interaction, revoke/rotate,
  power-loss tests и rollback.
- PRODUCTION: независимый security review и отдельное
  подтверждение настройки Secure Boot/Flash/NVS encryption.

Официальные источники:
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/provisioning/wifi_provisioning.html
- https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/storage/nvs_flash.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/security/flash-encryption.html

**Статус:** архитектурная рекомендация; ни crypto,
ни NVS, ни ESP32-S3 provisioning не запущены.
