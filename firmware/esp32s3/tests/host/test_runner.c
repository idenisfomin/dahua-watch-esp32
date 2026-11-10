#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_heap_caps.h"
#include "psram_test.h"

#define MIB (1024U * 1024U)
#define TEST_TOTAL (8U * MIB)
#define AVAILABLE (TEST_TOTAL - 2452U)
#define MAX_ALLOCS 16

typedef struct { void *ptr; size_t size; } fake_allocation_t;
static fake_allocation_t allocations[MAX_ALLOCS];
static size_t allocated;
static unsigned int calls;
static unsigned int fail_at_call;
static size_t simulated_free;
static bool inject_corruption;
static bool corruption_injected;
static unsigned int bulk_delay_count;

static void reset_fake_heap(void)
{
    assert(allocated == 0);
    for (unsigned int i = 0; i < MAX_ALLOCS; ++i) {
        assert(allocations[i].ptr == NULL);
    }
    calls = 0;
    fail_at_call = 0;
    simulated_free = AVAILABLE;
    inject_corruption = false;
    corruption_injected = false;
    bulk_delay_count = 0;
}

void *heap_caps_malloc(size_t size, uint32_t caps)
{
    assert((caps & MALLOC_CAP_SPIRAM) != 0);
    ++calls;
    if (calls == fail_at_call || size > simulated_free) {
        return NULL;
    }
    void *ptr = malloc(size);
    if (ptr == NULL) {
        return NULL;
    }
    for (unsigned int i = 0; i < MAX_ALLOCS; ++i) {
        if (allocations[i].ptr == NULL) {
            allocations[i].ptr = ptr;
            allocations[i].size = size;
            allocated += size;
            simulated_free -= size;
            return ptr;
        }
    }
    free(ptr);
    assert(!"mock registry overflow");
    return NULL;
}

void heap_caps_free(void *ptr)
{
    for (unsigned int i = 0; i < MAX_ALLOCS; ++i) {
        if (allocations[i].ptr == ptr) {
            simulated_free += allocations[i].size;
            allocated -= allocations[i].size;
            allocations[i].ptr = NULL;
            allocations[i].size = 0;
            free(ptr);
            return;
        }
    }
    assert(!"free of untracked pointer");
}

size_t heap_caps_get_free_size(uint32_t caps)
{
    return (caps & MALLOC_CAP_SPIRAM) ? simulated_free : (size_t)(380 * 1024);
}
size_t heap_caps_get_total_size(uint32_t caps)
{
    return (caps & MALLOC_CAP_SPIRAM) ? TEST_TOTAL : (size_t)(400 * 1024);
}
size_t heap_caps_get_minimum_free_size(uint32_t caps)
{
    return heap_caps_get_free_size(caps);
}
size_t heap_caps_get_largest_free_block(uint32_t caps)
{
    return heap_caps_get_free_size(caps);
}
bool esp_psram_is_initialized(void) { return true; }
size_t esp_psram_get_size(void) { return TEST_TOTAL; }
void vTaskDelay(uint32_t ticks)
{
    assert(ticks == 1U);
    if (inject_corruption && allocated == (7U * MIB)) {
        ++bulk_delay_count;
        /* 7 * 1 MiB / 64 KiB = 112 yields during the first bulk fill. */
        if (bulk_delay_count == 112U) {
            assert(allocations[0].ptr != NULL);
            ((uint8_t *)allocations[0].ptr)[0] ^= 0x01U;
            corruption_injected = true;
        }
    }
}
uint32_t uxTaskGetStackHighWaterMark(void *task) { (void)task; return 3072U; }

int main(void)
{
    reset_fake_heap();
    assert(psram_run_pattern_test());
    assert(allocated == 0);
    assert(simulated_free == AVAILABLE);
    printf("HOST_RUNNER_HAPPY_PATH_PASS\n");

    /* The second allocation (32 KiB) must fail, without leak or NULL access. */
    reset_fake_heap();
    fail_at_call = 2U;
    assert(!psram_run_pattern_test());
    assert(allocated == 0);
    assert(simulated_free == AVAILABLE);
    printf("HOST_RUNNER_INJECTED_OOM_PASS\n");

    /* Mutate the first byte after the entire first bulk fill, before verify. */
    reset_fake_heap();
    inject_corruption = true;
    assert(!psram_run_pattern_test());
    assert(corruption_injected);
    assert(allocated == 0);
    assert(simulated_free == AVAILABLE);
    printf("HOST_RUNNER_INJECTED_CORRUPTION_PASS\n");
    return 0;
}
