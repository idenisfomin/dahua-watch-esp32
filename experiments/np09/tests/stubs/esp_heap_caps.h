#ifndef DG_NP09_TEST_HEAP
#define DG_NP09_TEST_HEAP
#include <stddef.h>
#include <stdint.h>
#define MALLOC_CAP_INTERNAL UINT32_C(0x8)
size_t heap_caps_get_largest_free_block(uint32_t caps);
#endif
