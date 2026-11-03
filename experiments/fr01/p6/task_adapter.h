#ifndef FR01_P6_TASK_ADAPTER_H
#define FR01_P6_TASK_ADAPTER_H
#include "lifecycle.h"
#include <stdatomic.h>
#include "freertos/task.h"

#define P6_TASK_STACK_BYTES 4096U

/* Boot-static, zero initialized. The compiler target only REFERENCES
 * p6_task_start; app_main deliberately does not create the task. */
typedef struct {
    p6_runtime owner;
    StaticTask_t tcb;
    StackType_t stack[P6_TASK_STACK_BYTES / sizeof(StackType_t)];
    TaskHandle_t handle;
    atomic_bool poisoned;
    bool started;
} p6_task_ctx;

/* EXPERIMENT ONLY. No SDK network I/O in this task. Never delete/re-init
 * until callback quiescence and real resource ownership are proven. */
bool p6_task_start(p6_task_ctx *ctx);
#endif
