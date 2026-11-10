#pragma once
#include <stdbool.h>
typedef enum {ESP_FLASH_ENC_MODE_DEVELOPMENT=0,
              ESP_FLASH_ENC_MODE_RELEASE=1} esp_flash_enc_mode_t;
bool esp_flash_encryption_enabled(void);
esp_flash_enc_mode_t esp_get_flash_encryption_mode(void);
