#ifndef FR01_P6_TASK_ADAPTER_H
#define FR01_P6_TASK_ADAPTER_H
#include "lifecycle.h"
#include <stdatomic.h>
#include <stdint.h>
#include "freertos/task.h"

#define P6_TASK_STACK_BYTES 4096U

/* Owner is the sole writer, telemetry is an atomic reader. These counters
 * are diagnostic observations, never network readiness or a deadline proof. */
typedef struct {
    atomic_uint_fast32_t wakes;
    atomic_uint_fast32_t max_gap_ms;
    atomic_uint_fast32_t min_stack_free_bytes;
    atomic_uint_fast32_t fault_observations;
} p6_task_metrics;

/* Boot-static, zero initialized. The production-independent compile target
 * only REFERENCES p6_task_start; its app_main never creates the task. */
typedef struct {
    p6_runtime owner;
    StaticTask_t tcb;
    StackType_t stack[P6_TASK_STACK_BYTES / sizeof(StackType_t)];
    TaskHandle_t handle;
    atomic_bool poisoned;
    bool started;
    p6_task_metrics metrics;
    uint64_t metrics_last_ms;   /* Owner only, never read by observer. */
    bool metrics_seen;          /* Owner only. */
} p6_task_ctx;

/* EXPERIMENT ONLY. No SDK network I/O in this task. Never delete/re-init
 * until callback quiescence and real resource ownership are proven. */
bool p6_task_start(p6_task_ctx *ctx);

/* Single-owner measurement hook exposed for independent host oracle tests.
 * Stack HWM from ESP-IDF uxTaskGetStackHighWaterMark(NULL) is in BYTES. */
void p6_task_metrics_note(p6_task_ctx *ctx,uint64_t now,
                          uint32_t stack_free_bytes,bool fault);
#endif
