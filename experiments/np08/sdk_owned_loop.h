#ifndef DG_NP08_SDK_OWNED_LOOP_H
#define DG_NP08_SDK_OWNED_LOOP_H

#include "loop_owner.h"
#include "esp_event.h"

/* Self-owned experimental event loop, with *no task*.
 * This source is compiled against real IDF but never invoked by app_main.
 * No task other than owner may run the loop; producers only post via this
 * wrapper and cannot retain the internal handle.
 */
#define NP08_SDK_QUEUE_SIZE 8

typedef void (*np08_synthetic_cb)(void *context, int32_t id);
typedef struct {
    np08_owner *owner;       /* one boot-lifetime owner model */
    np06_session *session;   /* one boot-lifetime NP06 operation */
    tp_ticket ticket;
    esp_event_loop_handle_t handle;
    esp_event_handler_instance_t instance;
    esp_event_base_t base;
    int32_t event_id;
    np08_synthetic_cb callback;
    void *callback_context;
    bool created,registered; /* owner-only, not atomic */
} np08_sdk_loop;

/* Create custom loop task_name=NULL; register exactly one instance. */
np08_status np08_sdk_open(np08_sdk_loop *s,np08_owner *owner,
                           esp_event_base_t base,int32_t id,
                           np08_synthetic_cb callback,void *context);
/* Task producers only; nonblocking. NO ISR. */
np08_status np08_sdk_post(np08_sdk_loop *s,tp_ticket ticket);
/* Experimental bounded wait for custom-loop mutex/queue contention.
 * Limit per SDK wait stage; never portMAX_DELAY, no retry or network.
 * The NP08 producer lease spans the entire SDK call and its wait.
 * The original np08_sdk_post() remains strictly nonblocking. */
#define NP08_SDK_POST_MAX_WAIT_TICKS 10U
np08_status np08_sdk_post_bounded(np08_sdk_loop *s,tp_ticket ticket,
                                  TickType_t wait_ticks);
/* Owner only. A dispatch may execute callbacks synchronously. */
np08_status np08_sdk_dispatch(np08_sdk_loop *s);
/* Owner only; STOP, then wait for producer refs + callbacks + worker park.
 * On success uses SDK unregister, then SDK delete. No auto retry after
 * failure and no freeing application context. */
np08_status np08_sdk_stop(np08_sdk_loop *s);
np08_status np08_sdk_teardown(np08_sdk_loop *s);
/* No real HIL/witness; must never authorize NP07 release. */
np06_probe_result np08_sdk_runtime_witness(void *context,tp_ticket ticket);
#endif
