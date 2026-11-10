#include "task_adapter.h"
#include "esp_timer.h"
#include <stdint.h>
#include <stddef.h>
#include <limits.h>

_Static_assert((P6_TASK_STACK_BYTES % sizeof(StackType_t)) == 0,
               "Stack backing buffer must exactly cover ESP-IDF byte depth");

static uint64_t task_now(void)
{
    int64_t us=esp_timer_get_time();
    return us<0 ? 0 : (uint64_t)us / 1000U;
}

/* Caller is ONLY the P6 owner, metrics consumers use atomic loads. */
void p6_task_metrics_note(p6_task_ctx *ctx,uint64_t now,
                          uint32_t stack_free_bytes,bool fault)
{
    if(!ctx) return;
    if(ctx->metrics_seen) {
        uint64_t delta = now>=ctx->metrics_last_ms ?
                         now-ctx->metrics_last_ms : UINT64_MAX;
        uint_fast32_t bounded=delta>UINT32_MAX ? UINT32_MAX : (uint_fast32_t)delta;
        if(bounded>atomic_load(&ctx->metrics.max_gap_ms))
            atomic_store(&ctx->metrics.max_gap_ms,bounded);
    }
    ctx->metrics_last_ms=now;
    ctx->metrics_seen=true;
    if(stack_free_bytes<atomic_load(&ctx->metrics.min_stack_free_bytes))
        atomic_store(&ctx->metrics.min_stack_free_bytes,stack_free_bytes);
    if(fault) atomic_fetch_add(&ctx->metrics.fault_observations,1U);
    atomic_fetch_add(&ctx->metrics.wakes,1U);
}

static void p6_owner_task(void *arg)
{
    p6_task_ctx *ctx=(p6_task_ctx *)arg;
    TickType_t last=xTaskGetTickCount();
    const TickType_t interval=pdMS_TO_TICKS(P6_PERIOD_MS);
    for(;;) {
        uint64_t now=task_now();
        if(atomic_load(&ctx->poisoned))
            p5_hint(&ctx->owner.bridge.owner,P3_HINT_QUEUE_FAULT,now);
        p5_action a=p6_step(&ctx->owner,now);
        bool invalid=(a.kind==P5_FAULT_INTENT ||
                      a.kind==P5_CONNECT_INTENT ||
                      a.kind==P5_CANCEL_INTENT);
        if(a.kind==P5_CONNECT_INTENT || a.kind==P5_CANCEL_INTENT) {
            /* No network executor: refusing the intent is deliberately
             * safer than treating a queue operation as Wi-Fi/TLS. */
            p5_hint(&ctx->owner.bridge.owner,P3_HINT_QUEUE_FAULT,now);
        }
        /* This is the ESP-IDF-specific minimum FREE stack in bytes. */
        UBaseType_t free_bytes=uxTaskGetStackHighWaterMark(NULL);
        p6_task_metrics_note(ctx,now,(uint32_t)free_bytes,invalid);
        (void)xTaskDelayUntil(&last,interval);
    }
}
bool p6_task_start(p6_task_ctx *ctx)
{
    if(!ctx) return false;
    if(ctx->started) {
        /* Caller never mutates the P5 owner after task startup.
         * Owner processes the atomic poison on its next observation. */
        atomic_store(&ctx->poisoned,true);
        return false;
    }
    ctx->started=true;
    atomic_init(&ctx->poisoned,false);
    atomic_init(&ctx->metrics.wakes,0);
    atomic_init(&ctx->metrics.max_gap_ms,0);
    atomic_init(&ctx->metrics.min_stack_free_bytes,UINT32_MAX);
    atomic_init(&ctx->metrics.fault_observations,0);
    ctx->metrics_seen=false;
    if(!p6_init(&ctx->owner,task_now())) {
        atomic_store(&ctx->poisoned,true);
        return false;
    }
    ctx->handle=xTaskCreateStatic(p6_owner_task,"p6-owner",
                                   P6_TASK_STACK_BYTES,ctx,
                                   2,ctx->stack,&ctx->tcb);
    if(!ctx->handle) {
        atomic_store(&ctx->poisoned,true);
        p5_hint(&ctx->owner.bridge.owner,P3_HINT_QUEUE_FAULT,
                ctx->owner.last_observed_ms);
        return false;
    }
    return true;
}
