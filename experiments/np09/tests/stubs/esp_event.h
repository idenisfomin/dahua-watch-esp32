#ifndef DG_NP09_TEST_ESP_EVENT
#define DG_NP09_TEST_ESP_EVENT
#include "../../../np08/tests/stubs/esp_event.h"
#define ESP_EVENT_DEFINE_BASE(id) esp_event_base_t const id = #id
#endif
