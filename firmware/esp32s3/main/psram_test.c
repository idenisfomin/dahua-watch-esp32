#include "psram_test.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psram_patterns.h"

/*
 * Fixed limits established BEFORE HIL:
 *   - 4 KiB, 32 KiB, 256 KiB, 1 MiB individual allocations
 *   - 7 simultaneously allocated 1 MiB blocks (at most 7 MiB)
 *   - 3 complete bulk cycles, 6 patterns, every byte compared
 *   - 64 KiB scheduling intervals to avoid starving other FreeRTOS tasks
 *
 * Test coverage is 7 MiB of simultaneously allocated logical PSRAM bytes,
 * not proof of every physical address in the reported 8 MiB device.
 */
#define KIB                (1024U)
#define MIB                (1024U * KIB)
#define BULK_BLOCK_BYTES   MIB
#define BULK_BLOCK_COUNT   (7U)
#define BULK_CYCLES        (3U)
#define SERVICE_INTERVAL   (64U * KIB)
#define EXPECTED_PSRAM     (8U * MIB)

typedef struct {
    size_t verified_bytes;
    size_t simultaneous_coverage_bytes;
    size_t allocation_failures;
    size_t mismatches;
} psram_test_report_t;

static void fill_bytes(uint8_t *data, size_t length,
                       size_t logical_offset, psram_pattern_t pattern)
{
    volatile uint8_t *const bytes = (volatile uint8_t *)data;

    for (size_t index = 0; index < length; ++index) {
        bytes[index] = psram_pattern_byte(pattern, logical_offset + index);
        if (((index + 1U) % SERVICE_INTERVAL) == 0U) {
            vTaskDelay(1);
        }
    }
}

static bool verify_bytes(const uint8_t *data, size_t length,
                         size_t logical_offset, psram_pattern_t pattern,
                         psram_test_report_t *report)
{
    const volatile uint8_t *const bytes = (const volatile uint8_t *)data;

    for (size_t index = 0; index < length; ++index) {
        const uint8_t expected = psram_pattern_byte(pattern, logical_offset + index);
        const uint8_t actual = bytes[index];
        if (actual != expected) {
            ++report->mismatches;
            printf("T104C_FAIL reason=mismatch pattern=%s offset=%zu expected=%02x actual=%02x\n",
                   psram_pattern_name(pattern), logical_offset + index,
                   (unsigned int)expected, (unsigned int)actual);
            return false;
        }
        ++report->verified_bytes;
        if (((index + 1U) % SERVICE_INTERVAL) == 0U) {
            vTaskDelay(1);
        }
    }
    return true;
}

static bool verify_free_heap(const char *phase, size_t initial_free)
{
    const size_t current_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    printf("T104C_HEAP phase=%s initial=%zu free=%zu largest=%zu\n",
           phase, initial_free, current_free, largest);
    if (current_free != initial_free) {
        printf("T104C_FAIL reason=heap_free_changed phase=%s\n", phase);
        return false;
    }
    return true;
}

static bool check_individual_allocations(psram_test_report_t *report)
{
    const size_t sizes[] = { 4U * KIB, 32U * KIB, 256U * KIB, MIB };
    const size_t initial_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    for (size_t size_index = 0; size_index < sizeof(sizes) / sizeof(sizes[0]); ++size_index) {
        uint8_t *buffer = heap_caps_malloc(sizes[size_index],
                                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (buffer == NULL) {
            ++report->allocation_failures;
            printf("T104C_FAIL reason=small_allocation size=%zu\n", sizes[size_index]);
            return false;
        }

        bool valid = true;
        for (int p = 0; p < (int)PSRAM_PATTERN_COUNT; ++p) {
            const psram_pattern_t pattern = (psram_pattern_t)p;
            fill_bytes(buffer, sizes[size_index], 0U, pattern);
            if (!verify_bytes(buffer, sizes[size_index], 0U, pattern, report)) {
                valid = false;
                break;
            }
        }
        heap_caps_free(buffer);
        if (!valid) {
            return false;
        }

        printf("T104C_SMALL_PASS size=%zu patterns=%d\n",
               sizes[size_index], (int)PSRAM_PATTERN_COUNT);
        if (!verify_free_heap("small", initial_free)) {
            return false;
        }
    }
    return true;
}

static bool check_concurrent_allocations(psram_test_report_t *report)
{
    uint8_t *blocks[BULK_BLOCK_COUNT] = { NULL };
    bool ok = false;
    const size_t initial_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    for (size_t i = 0; i < BULK_BLOCK_COUNT; ++i) {
        blocks[i] = heap_caps_malloc(BULK_BLOCK_BYTES,
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (blocks[i] == NULL) {
            ++report->allocation_failures;
            printf("T104C_FAIL reason=bulk_allocation block=%zu size=%u\n",
                   i, (unsigned int)BULK_BLOCK_BYTES);
            goto cleanup;
        }
    }
    /* Count only a fully allocated concurrent test region as tested coverage. */
    report->simultaneous_coverage_bytes = (size_t)BULK_BLOCK_COUNT * BULK_BLOCK_BYTES;

    printf("T104C_BULK_ALLOCATED blocks=%u bytes=%zu\n",
           (unsigned int)BULK_BLOCK_COUNT, report->simultaneous_coverage_bytes);

    for (unsigned int cycle = 0; cycle < BULK_CYCLES; ++cycle) {
        for (int p = 0; p < (int)PSRAM_PATTERN_COUNT; ++p) {
            const psram_pattern_t pattern = (psram_pattern_t)p;
            /*
             * Finish WRITING all blocks before starting to verify ANY block:
             * keeps the full data set resident between write and read phases.
             */
            for (size_t block = 0; block < BULK_BLOCK_COUNT; ++block) {
                fill_bytes(blocks[block], BULK_BLOCK_BYTES,
                           block * BULK_BLOCK_BYTES, pattern);
            }
            for (size_t block = 0; block < BULK_BLOCK_COUNT; ++block) {
                if (!verify_bytes(blocks[block], BULK_BLOCK_BYTES,
                                  block * BULK_BLOCK_BYTES, pattern, report)) {
                    goto cleanup;
                }
            }
            printf("T104C_PATTERN_PASS cycle=%u pattern=%s bytes=%zu\n",
                   cycle + 1U, psram_pattern_name(pattern),
                   (size_t)BULK_BLOCK_COUNT * BULK_BLOCK_BYTES);
        }
        printf("T104C_CYCLE_PASS cycle=%u patterns=%d\n",
               cycle + 1U, (int)PSRAM_PATTERN_COUNT);
    }
    ok = true;

cleanup:
    for (size_t i = BULK_BLOCK_COUNT; i > 0; --i) {
        if (blocks[i - 1U] != NULL) {
            heap_caps_free(blocks[i - 1U]);
        }
    }
    /* Always verify allocator recovery, including after a failed test. */
    if (!verify_free_heap("bulk", initial_free)) {
        ok = false;
    }
    return ok;
}

static bool check_expected_allocation_failure(void)
{
    /* Must fail without exhausting a live heap or dereferencing NULL. */
    const size_t request = esp_psram_get_size() + 4096U;
    const size_t before = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void *unexpected = heap_caps_malloc(request, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (unexpected != NULL) {
        heap_caps_free(unexpected);
        printf("T104C_FAIL reason=unexpected_oversize_allocation size=%zu\n", request);
        return false;
    }
    const size_t after = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (before != after) {
        printf("T104C_FAIL reason=heap_changed_after_expected_oom before=%zu after=%zu\n",
               before, after);
        return false;
    }
    printf("T104C_EXPECTED_OOM_PASS request=%zu\n", request);
    return true;
}

bool psram_run_pattern_test(void)
{
    psram_test_report_t report = {0};
    const size_t api_size = esp_psram_get_size();
    const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    const size_t initial_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    printf("T104C_START seed=0x%08x small=4K,32K,256K,1M bulk=7x1M cycles=%u patterns=%d\n",
           (unsigned int)PSRAM_PATTERN_SEED, (unsigned int)BULK_CYCLES,
           (int)PSRAM_PATTERN_COUNT);
    printf("T104C_BASELINE api=%zu heap_total=%zu heap_free=%zu internal_free=%zu stack_hwm_bytes=%u\n",
           api_size, psram_total, initial_free,
           heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
           (unsigned int)uxTaskGetStackHighWaterMark(NULL));

    if (!esp_psram_is_initialized() || api_size < EXPECTED_PSRAM ||
        psram_total < EXPECTED_PSRAM || initial_free < 7U * MIB + 64U * KIB) {
        printf("T104C_RESULT FAIL reason=psram_precondition api=%zu heap_total=%zu free=%zu\n",
               api_size, psram_total, initial_free);
        return false;
    }

    bool ok = check_individual_allocations(&report);
    if (ok) {
        ok = check_concurrent_allocations(&report);
    }
    if (ok) {
        ok = check_expected_allocation_failure();
    }
    if (!verify_free_heap("final", initial_free)) {
        ok = false;
    }

    printf("T104C_SUMMARY result=%s verified_bytes=%zu simultaneous_bytes=%zu "
           "mismatches=%zu allocation_failures=%zu internal_free=%zu "
           "psram_min_free=%zu psram_largest=%zu stack_hwm_bytes=%u\n",
           ok ? "PASS" : "FAIL", report.verified_bytes,
           report.simultaneous_coverage_bytes, report.mismatches,
           report.allocation_failures,
           heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
           heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
           heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
           (unsigned int)uxTaskGetStackHighWaterMark(NULL));
    printf("T104C_RESULT %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
