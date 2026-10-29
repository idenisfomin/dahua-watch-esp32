#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_heap_caps.h"
#include "memory_profile.h"

#define MAX_ALLOCS 40U
#define INITIAL_FREE 384880U
typedef struct {
    uint8_t *p;
    size_t length;
} mock_alloc_t;

static mock_alloc_t allocations[MAX_ALLOCS];
static size_t free_bytes = INITIAL_FREE;
static size_t minimum_free = INITIAL_FREE;
static size_t outstanding;
static unsigned int call_index;
static unsigned int injected_malloc_failure_at;
static bool injected_corruption;
static bool corrupt_enabled;
static bool corrupted_once;
static bool inject_integrity_failure;
static unsigned int delay_count;
static uint32_t stack_min = 1920U;

static void reset(void)
{
    assert(outstanding == 0U);
    for (size_t i = 0; i < MAX_ALLOCS; ++i) {
        assert(allocations[i].p == NULL);
    }
    free_bytes = INITIAL_FREE;
    minimum_free = INITIAL_FREE;
    call_index = 0;
    injected_malloc_failure_at = 0;
    injected_corruption = false;
    corrupt_enabled = false;
    corrupted_once = false;
    inject_integrity_failure = false;
    delay_count = 0;
    stack_min = 1920U;
}

void *heap_caps_malloc(size_t bytes, uint32_t caps)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    ++call_index;
    if (bytes > free_bytes || call_index == injected_malloc_failure_at) {
        return NULL;
    }
    for (size_t i = 0; i < MAX_ALLOCS; ++i) {
        if (allocations[i].p == NULL) {
            uint8_t *p = malloc(bytes);
            if (p == NULL) {
                return NULL;
            }
            allocations[i] = (mock_alloc_t){p,bytes};
            free_bytes -= bytes;
            if (free_bytes < minimum_free) {
                minimum_free = free_bytes;
            }
            ++outstanding;
            return p;
        }
    }
    assert(!"host test exceeded mock registry");
    return NULL;
}

void heap_caps_free(void *ptr)
{
    for (size_t i = 0; i < MAX_ALLOCS; ++i) {
        if (allocations[i].p == ptr && ptr != NULL) {
            free_bytes += allocations[i].length;
            free(ptr);
            allocations[i] = (mock_alloc_t){0};
            --outstanding;
            return;
        }
    }
    assert(!"host mock detected invalid free");
}

size_t heap_caps_get_free_size(uint32_t caps)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return free_bytes;
}

size_t heap_caps_get_total_size(uint32_t caps)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return 402380U;
}

size_t heap_caps_get_minimum_free_size(uint32_t caps)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return minimum_free;
}

size_t heap_caps_get_largest_free_block(uint32_t caps)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return free_bytes - (free_bytes / 5U);
}

bool heap_caps_check_integrity(uint32_t caps, bool print_errors)
{
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    assert(!print_errors);
    return !inject_integrity_failure;
}

uint32_t uxTaskGetStackHighWaterMark(void *task)
{
    assert(task == NULL);
    return stack_min;
}

void vTaskDelay(uint32_t ticks)
{
    assert(ticks == 1U);
    ++delay_count;
    /* The 3rd yield occurs after all 24 initial allocations. */
    if (corrupt_enabled && !corrupted_once && delay_count == 3U) {
        assert(outstanding == 24U);
        /* An odd (still-live) block will be checked after replacement. */
        for (size_t i = 0; i < MAX_ALLOCS; ++i) {
            if (allocations[i].p != NULL && allocations[i].length == 2048U &&
                allocations[i].p[0] == 0x61U) {
                allocations[i].p[0] ^= 0x01U;
                corrupted_once = true;
                injected_corruption = true;
                break;
            }
        }
        assert(corrupted_once);
    }
}

int main(void)
{
    reset();
    assert(memory_profile_run());
    assert(outstanding == 0U && free_bytes == INITIAL_FREE);
    puts("HOST_T104D_HAPPY_PASS");

    reset();
    injected_malloc_failure_at = 9U;
    assert(!memory_profile_run());
    assert(outstanding == 0U && free_bytes == INITIAL_FREE);
    puts("HOST_T104D_INJECTED_OOM_PASS");

    reset();
    injected_malloc_failure_at = 26U; /* fail second replacement */
    assert(!memory_profile_run());
    assert(outstanding == 0U && free_bytes == INITIAL_FREE);
    puts("HOST_T104D_REPLACEMENT_OOM_PASS");

    reset();
    corrupt_enabled = true;
    assert(!memory_profile_run());
    assert(injected_corruption);
    assert(outstanding == 0U && free_bytes == INITIAL_FREE);
    puts("HOST_T104D_CORRUPTION_PASS");

    reset();
    stack_min = 800U; /* Invalid initial free stack budget. */
    assert(!memory_profile_run());
    assert(outstanding == 0U);
    puts("HOST_T104D_STACK_GATE_PASS");

    reset();
    inject_integrity_failure = true;
    assert(!memory_profile_run());
    assert(outstanding == 0U);
    puts("HOST_T104D_INTEGRITY_GATE_PASS");
    return 0;
}
