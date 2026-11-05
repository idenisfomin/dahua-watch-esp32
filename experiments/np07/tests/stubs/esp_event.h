#ifndef NP07_TEST_ESP_EVENT_H
#define NP07_TEST_ESP_EVENT_H
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
typedef const char *esp_event_base_t;
typedef void *esp_event_handler_instance_t;
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t event_base,
    int32_t event_id,esp_event_handler_instance_t instance);
#endif
