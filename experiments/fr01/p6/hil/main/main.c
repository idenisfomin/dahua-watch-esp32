/*
 * FR-01/P6 experimental HIL: real FreeRTOS task, NO Wi-Fi, Dahua, Telegram,
 * sockets, NVS, network proof, credential access, or runtime flash operations.
 * Must be restored with original factory image after isolated measurements.
 */
#include "p6/task_adapter.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <limits.h>

#define P6_HIL_DURATION_SEC 12U
static p6_task_ctx ctx;

void app_main(void)
{
    printf("P6HIL_BEGIN v1 period_ms=%" PRIu64
           " max_gap_ms=%" PRIu64 " stack_bytes=%u reset_reason=%d network=disabled\n",
           (uint64_t)P6_PERIOD_MS,(uint64_t)P6_MAX_GAP_MS,
           P6_TASK_STACK_BYTES,(int)esp_reset_reason());
    if(!p6_task_start(&ctx)) {
        puts("P6HIL_START_FAIL; no network activity");
        return;
    }

    for(unsigned i=1;i<=P6_HIL_DURATION_SEC;++i) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        uint_fast32_t count=atomic_load(&ctx.metrics.wakes);
        uint_fast32_t gap=atomic_load(&ctx.metrics.max_gap_ms);
        uint_fast32_t stack=atomic_load(&ctx.metrics.min_stack_free_bytes);
        uint_fast32_t errors=atomic_load(&ctx.metrics.fault_observations);
        printf("P6HIL_SAMPLE second=%u wakes=%" PRIuFAST32
               " max_gap_ms=%" PRIuFAST32
               " min_stack_free_bytes=%" PRIuFAST32
               " faults=%" PRIuFAST32
               " heap_free_bytes=%" PRIu32
               " heap_min_free_bytes=%" PRIu32 "\n",
               i,count,gap,stack==UINT32_MAX?0:stack,errors,
               esp_get_free_heap_size(),esp_get_minimum_free_heap_size());
        if(errors!=0) {
            puts("P6HIL_FAIL owner observation fault");
            return;
        }
    }
    printf("P6HIL_COMPLETE wakes=%" PRIuFAST32
           " max_gap_ms=%" PRIuFAST32
           " faults=%" PRIuFAST32
           " network=disabled\n",
           atomic_load(&ctx.metrics.wakes),
           atomic_load(&ctx.metrics.max_gap_ms),
           atomic_load(&ctx.metrics.fault_observations));
}
