#ifndef DG_NP09_TEST_SYSTEM
#define DG_NP09_TEST_SYSTEM
#include <stdint.h>
uint32_t esp_get_free_internal_heap_size(void);
uint32_t esp_get_free_heap_size(void);
uint32_t esp_get_minimum_free_heap_size(void);
#endif
