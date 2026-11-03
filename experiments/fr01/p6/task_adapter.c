#include "task_adapter.h"
#include "esp_timer.h"
#include <stdint.h>
#include <stddef.h>

_Static_assert((P6_TASK_STACK_BYTES % sizeof(StackType_t)) == 0,
               "Stack backing buffer must exactly cover ESP-IDF byte depth");

static uint64_t task_now(void)
{
    int64_t us=esp_timer_get_time();
    return us<0 ? 0 : (uint64_t)us / 1000U;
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
        if(a.kind==P5_CONNECT_INTENT || a.kind==P5_CANCEL_INTENT) {
            /* No network executor: refusing the intent is deliberately
             * safer than treating a queue operation as Wi-Fi/TLS. */
            p5_hint(&ctx->owner.bridge.owner,P3_HINT_QUEUE_FAULT,now);
        }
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
