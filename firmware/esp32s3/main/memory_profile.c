#include "memory_profile.h"

#include <stdint.h>
#include <stdio.h>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/*
 * T104-D1: internal DRAM only; deliberately NO external-memory stacks.
 * Test 24 x 2048-byte blocks, free the even ones, allocate 12 x 1024-byte
 * replacements, verify all live blocks, and free everything for 3 rounds.
 * Largest-free-block and stack watermark are reported, not extrapolated
 * to future Wi-Fi/TLS workloads.
 */
#define INTERNAL_CAPS       (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
#define PRIMARY_BLOCKS      24U
#define PRIMARY_BYTES       2048U
#define REPLACEMENT_BLOCKS  (PRIMARY_BLOCKS / 2U)
#define REPLACEMENT_BYTES   1024U
#define ROUNDS              3U
#define RESERVE_BYTES       (192U * 1024U)
#define STACK_FLOOR_BYTES   1024U

static bool bytes_match(const uint8_t *ptr, size_t count, uint8_t value)
{
    const volatile uint8_t *data = (const volatile uint8_t *)ptr;
    for (size_t i = 0; i < count; ++i) {
        if (data[i] != value) {
            return false;
        }
    }
    return true;
}

static void bytes_fill(uint8_t *ptr, size_t count, uint8_t value)
{
    volatile uint8_t *data = (volatile uint8_t *)ptr;
    for (size_t i = 0; i < count; ++i) {
        data[i] = value;
    }
}

static bool check_heap_and_stack(const char *phase, size_t baseline_free,
                                 size_t baseline_largest, bool expect_released)
{
    const size_t free_now = heap_caps_get_free_size(INTERNAL_CAPS);
    const size_t largest_now = heap_caps_get_largest_free_block(INTERNAL_CAPS);
    const size_t minimum = heap_caps_get_minimum_free_size(INTERNAL_CAPS);
    const unsigned int stack_hwm = (unsigned int)uxTaskGetStackHighWaterMark(NULL);
    printf("T104D_MEM phase=%s free=%zu largest=%zu minimum=%zu stack_hwm_bytes=%u\n",
           phase, free_now, largest_now, minimum, stack_hwm);

    if (!heap_caps_check_integrity(INTERNAL_CAPS, false)) {
        printf("T104D_FAIL reason=heap_integrity phase=%s\n", phase);
        return false;
    }
    if (stack_hwm < STACK_FLOOR_BYTES) {
        printf("T104D_FAIL reason=stack_reserve phase=%s hwm=%u\n",
               phase, stack_hwm);
        return false;
    }
    if (expect_released &&
        (free_now != baseline_free || largest_now < baseline_largest / 2U)) {
        printf("T104D_FAIL reason=heap_not_recovered phase=%s free=%zu initial=%zu largest=%zu initial_largest=%zu\n",
               phase, free_now, baseline_free, largest_now, baseline_largest);
        return false;
    }
    if (!expect_released && free_now < RESERVE_BYTES) {
        printf("T104D_FAIL reason=internal_reserve phase=%s free=%zu\n",
               phase, free_now);
        return false;
    }
    return true;
}

bool memory_profile_run(void)
{
    const size_t baseline = heap_caps_get_free_size(INTERNAL_CAPS);
    const size_t baseline_largest = heap_caps_get_largest_free_block(INTERNAL_CAPS);
    const unsigned int initial_stack = (unsigned int)uxTaskGetStackHighWaterMark(NULL);

    printf("T104D_START primary=%u block=%u replacements=%u replacement_bytes=%u rounds=%u\n",
           PRIMARY_BLOCKS, PRIMARY_BYTES, REPLACEMENT_BLOCKS,
           REPLACEMENT_BYTES, ROUNDS);
    printf("T104D_BASELINE internal_total=%zu internal_free=%zu largest=%zu minimum=%zu stack_hwm_bytes=%u\n",
           heap_caps_get_total_size(INTERNAL_CAPS), baseline, baseline_largest,
           heap_caps_get_minimum_free_size(INTERNAL_CAPS), initial_stack);

    if (baseline < RESERVE_BYTES + PRIMARY_BLOCKS * PRIMARY_BYTES ||
        baseline_largest < PRIMARY_BYTES ||
        initial_stack < STACK_FLOOR_BYTES ||
        !heap_caps_check_integrity(INTERNAL_CAPS, false)) {
        printf("T104D_RESULT FAIL reason=precondition\n");
        return false;
    }

    bool all_ok = true;
    for (unsigned int round = 0; round < ROUNDS && all_ok; ++round) {
        uint8_t *primary[PRIMARY_BLOCKS] = { 0 };
        uint8_t *replacement[REPLACEMENT_BLOCKS] = { 0 };
        bool ok = true;

        for (size_t i = 0; i < PRIMARY_BLOCKS; ++i) {
            primary[i] = heap_caps_malloc(PRIMARY_BYTES, INTERNAL_CAPS);
            if (primary[i] == NULL) {
                printf("T104D_FAIL reason=primary_oom round=%u index=%zu\n",
                       round + 1U, i);
                ok = false;
                break;
            }
            bytes_fill(primary[i], PRIMARY_BYTES, (uint8_t)(0x60U + i));
            if ((i % 8U) == 7U) {
                vTaskDelay(1);
            }
        }
        if (ok) {
            for (size_t i = 0; i < PRIMARY_BLOCKS; i += 2U) {
                if (!bytes_match(primary[i], PRIMARY_BYTES,
                                 (uint8_t)(0x60U + i))) {
                    printf("T104D_FAIL reason=primary_mismatch round=%u index=%zu\n",
                           round + 1U, i);
                    ok = false;
                    break;
                }
                heap_caps_free(primary[i]);
                primary[i] = NULL;
            }
        }
        if (ok) {
            for (size_t i = 0; i < REPLACEMENT_BLOCKS; ++i) {
                replacement[i] = heap_caps_malloc(REPLACEMENT_BYTES, INTERNAL_CAPS);
                if (replacement[i] == NULL) {
                    printf("T104D_FAIL reason=replacement_oom round=%u index=%zu\n",
                           round + 1U, i);
                    ok = false;
                    break;
                }
                bytes_fill(replacement[i], REPLACEMENT_BYTES,
                           (uint8_t)(0xA0U + i));
            }
        }
        if (ok) {
            for (size_t i = 1; i < PRIMARY_BLOCKS; i += 2U) {
                if (!bytes_match(primary[i], PRIMARY_BYTES,
                                 (uint8_t)(0x60U + i))) {
                    printf("T104D_FAIL reason=live_block_mismatch round=%u index=%zu\n",
                           round + 1U, i);
                    ok = false;
                    break;
                }
            }
        }
        if (ok) {
            for (size_t i = 0; i < REPLACEMENT_BLOCKS; ++i) {
                if (!bytes_match(replacement[i], REPLACEMENT_BYTES,
                                 (uint8_t)(0xA0U + i))) {
                    printf("T104D_FAIL reason=replacement_mismatch round=%u index=%zu\n",
                           round + 1U, i);
                    ok = false;
                    break;
                }
            }
        }
        if (ok) {
            ok = check_heap_and_stack("fragmented", baseline,
                                      baseline_largest, false);
        }

        /* Cleanup even on failed allocation/data comparison. */
        for (size_t i = REPLACEMENT_BLOCKS; i > 0; --i) {
            if (replacement[i - 1U] != NULL) {
                heap_caps_free(replacement[i - 1U]);
            }
        }
        for (size_t i = PRIMARY_BLOCKS; i > 0; --i) {
            if (primary[i - 1U] != NULL) {
                heap_caps_free(primary[i - 1U]);
            }
        }
        if (!check_heap_and_stack("recovered", baseline, baseline_largest, true)) {
            ok = false;
        }
        if (!ok) {
            all_ok = false;
        } else {
            printf("T104D_ROUND_PASS round=%u\n", round + 1U);
        }
        vTaskDelay(1);
    }

    /* Controlled OOM must be harmless, even if free differs from total. */
    if (all_ok) {
        const size_t current_free = heap_caps_get_free_size(INTERNAL_CAPS);
        void *const oversize = heap_caps_malloc(current_free + 65536U, INTERNAL_CAPS);
        if (oversize != NULL) {
            heap_caps_free(oversize);
            printf("T104D_FAIL reason=unexpected_oversized_allocation\n");
            all_ok = false;
        } else if (heap_caps_get_free_size(INTERNAL_CAPS) != current_free) {
            printf("T104D_FAIL reason=oom_changed_heap\n");
            all_ok = false;
        } else {
            printf("T104D_EXPECTED_OOM_PASS\n");
        }
    }

    if (!check_heap_and_stack("final", baseline, baseline_largest, true)) {
        all_ok = false;
    }
    printf("T104D_SUMMARY result=%s initial_free=%zu final_free=%zu initial_largest=%zu final_largest=%zu min_free=%zu stack_hwm_bytes=%u\n",
           all_ok ? "PASS" : "FAIL", baseline,
           heap_caps_get_free_size(INTERNAL_CAPS), baseline_largest,
           heap_caps_get_largest_free_block(INTERNAL_CAPS),
           heap_caps_get_minimum_free_size(INTERNAL_CAPS),
           (unsigned int)uxTaskGetStackHighWaterMark(NULL));
    printf("T104D_RESULT %s\n", all_ok ? "PASS" : "FAIL");
    return all_ok;
}
