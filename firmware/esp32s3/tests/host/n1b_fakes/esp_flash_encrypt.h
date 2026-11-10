#ifndef N1B_HOST_FAKE_FLASH_ENCRYPT_H
#define N1B_HOST_FAKE_FLASH_ENCRYPT_H
#include <stdbool.h>
typedef enum {
  ESP_FLASH_ENC_MODE_DISABLED=0,
  ESP_FLASH_ENC_MODE_DEVELOPMENT=1,
  ESP_FLASH_ENC_MODE_RELEASE=2
} esp_flash_enc_mode_t;
bool esp_flash_encryption_enabled(void);
esp_flash_enc_mode_t esp_get_flash_encryption_mode(void);
#endif
