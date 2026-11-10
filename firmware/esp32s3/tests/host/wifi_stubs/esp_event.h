#pragma once
#include <stdint.h>
#include "esp_err.h"
typedef const char *esp_event_base_t;
typedef void (*esp_event_handler_t)(void *,esp_event_base_t,int32_t,void *);
typedef void *esp_event_handler_instance_t;
extern const char mock_wifi_base,mock_ip_base;
#define WIFI_EVENT (&mock_wifi_base)
#define IP_EVENT (&mock_ip_base)
#define ESP_EVENT_ANY_ID (-1)
esp_err_t esp_event_handler_instance_register(esp_event_base_t,int32_t,esp_event_handler_t,void *,esp_event_handler_instance_t *);
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t,int32_t,esp_event_handler_instance_t);
