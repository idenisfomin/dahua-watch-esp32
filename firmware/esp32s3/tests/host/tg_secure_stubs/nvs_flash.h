#pragma once
#include "nvs.h"
#include <stdint.h>
#define ESP_ERR_NVS_NOT_INITIALIZED 0x1101
typedef struct {uint8_t eky[32],tky[32];} nvs_sec_cfg_t;
typedef struct {unsigned fake;} nvs_sec_scheme_t;
esp_err_t nvs_flash_deinit_partition(const char *);
esp_err_t nvs_flash_secure_init_partition(const char *,nvs_sec_cfg_t *);
esp_err_t nvs_flash_read_security_cfg_v2(nvs_sec_scheme_t *,nvs_sec_cfg_t *);
