#pragma once
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>
typedef unsigned hmac_key_id_t;
esp_err_t esp_hmac_calculate(hmac_key_id_t,const void *,size_t,uint8_t *);
