#pragma once
#include "nvs_flash.h"
typedef struct {unsigned fake;} nvs_sec_config_hmac_t;
#define NVS_SEC_PROVIDER_CFG_HMAC_DEFAULT() ((nvs_sec_config_hmac_t){0})
esp_err_t nvs_sec_provider_register_hmac(const nvs_sec_config_hmac_t *,nvs_sec_scheme_t **);
esp_err_t nvs_sec_provider_deregister(nvs_sec_scheme_t *);
