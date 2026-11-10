#include "h03_probe.h"

#include "../np08/sdk_owned_loop.h"

#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

ESP_EVENT_DEFINE_BASE(NP09_H03_SYNTHETIC_EVENT);

#define H03_EVENT_ID 7
#define H03_NOTIFY_TIMEOUT_MS 2000U
#define H03_PRODUCER_STACK_SIZE 4096U

/* All contexts, the TCB, and stack have boot lifetime, including on failure. */
static np06_session h03_session;
static np08_owner h03_owner;
static np08_sdk_loop h03_loop;
static StaticTask_t h03_producer_tcb;
static StackType_t h03_producer_stack[H03_PRODUCER_STACK_SIZE];
static TaskHandle_t h03_owner_task;
static TaskHandle_t h03_producer_task;
static atomic_int h03_late_result[2];
static atomic_uint h03_hits;
static atomic_bool h03_wrong_owner;
static bool h03_invoked;

static const tp_ticket h03_ticket = {
    .epoch=1U, .serial=1U, .owner_id=99U
};

static void h03_callback(void *context, int32_t id) {
    (void)context;
    if (id != H03_EVENT_ID || xTaskGetCurrentTaskHandle() != h03_owner_task) {
        atomic_store_explicit(&h03_wrong_owner, true, memory_order_release);
    }
    atomic_fetch_add_explicit(&h03_hits, 1U, memory_order_acq_rel);
}

static void h03_producer(void *context) {
    (void)context;
    /* READY only; producer cannot post before owner sends first notification. */
    xTaskNotifyGive(h03_owner_task);

    for (unsigned stage=0; stage<2U; ++stage) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const np08_status r=np08_sdk_post(&h03_loop, h03_ticket);
        atomic_store_explicit(&h03_late_result[stage], (int)r,
                              memory_order_release);
        xTaskNotifyGive(h03_owner_task);
    }
    /* No vTaskDelete, no implicit join. Preserve static context until reboot. */
    for (;;) (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

static int h03_fail(const char *stage) {
    /* Never unregister or delete after uncertain worker completion. */
    printf("NP09H03|EVENT|name=%s|status=fail\n", stage);
    printf("NP09H03|END|result=fail|hits=%lu\n",
           (unsigned long)atomic_load_explicit(&h03_hits, memory_order_acquire));
    return -1;
}

static bool h03_owner_wait(void) {
    return ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(H03_NOTIFY_TIMEOUT_MS)) == 1U;
}

static bool h03_late_attempt(unsigned stage) {
    if (!h03_producer_task || stage > 1U) return false;
    xTaskNotifyGive(h03_producer_task);
    if (!h03_owner_wait()) return false;
    if (atomic_load_explicit(&h03_late_result[stage], memory_order_acquire)
            != (int)NP08_BLOCKED)
        return false;
    if (atomic_load_explicit(&h03_hits, memory_order_acquire) != 1U)
        return false;
    if (atomic_load_explicit(&h03_wrong_owner, memory_order_acquire))
        return false;
    if (np08_lease_count(&h03_owner) != 0U)
        return false;
    return true;
}

int np09_h03_run(void) {
    printf("NP09H03|BEGIN|v=1|mode=late_producer|sdk=5.5.6\n");
    if (h03_invoked) return h03_fail("second_run");
    h03_invoked=true;
    h03_owner_task=xTaskGetCurrentTaskHandle();
    if (!h03_owner_task) return h03_fail("owner_handle");
    atomic_init(&h03_late_result[0], -1);
    atomic_init(&h03_late_result[1], -1);
    atomic_init(&h03_hits, 0U);
    atomic_init(&h03_wrong_owner, false);

    if (np06_init(&h03_session)!=NP06_OK ||
        np06_bind(&h03_session,h03_ticket,0U,2000U)!=NP06_OK ||
        np08_init(&h03_owner,&h03_session,h03_ticket)!=NP08_OK)
        return h03_fail("init");

    if (np08_sdk_open(&h03_loop,&h03_owner,NP09_H03_SYNTHETIC_EVENT,
                      H03_EVENT_ID,h03_callback,NULL)!=NP08_OK)
        return h03_fail("open");
    printf("NP09H03|EVENT|name=open|status=ok\n");

    if (np06_worker_begin(&h03_session,h03_ticket)!=NP06_OK ||
        np08_sdk_post(&h03_loop,h03_ticket)!=NP08_OK ||
        np08_sdk_dispatch(&h03_loop)!=NP08_OK ||
        atomic_load_explicit(&h03_hits,memory_order_acquire)!=1U ||
        atomic_load_explicit(&h03_wrong_owner,memory_order_acquire))
        return h03_fail("dispatch");
    printf("NP09H03|EVENT|name=dispatch|status=ok|hits=1\n");

    h03_producer_task=xTaskCreateStatic(
        h03_producer,"h03_late",H03_PRODUCER_STACK_SIZE,NULL,
        tskIDLE_PRIORITY+1U,h03_producer_stack,&h03_producer_tcb);
    if (!h03_producer_task || !h03_owner_wait())
        return h03_fail("worker_ready");
    printf("NP09H03|EVENT|name=worker_ready|status=ok\n");

    if (np06_worker_park(&h03_session,h03_ticket)!=NP06_OK)
        return h03_fail("park");
    printf("NP09H03|EVENT|name=park|status=ok\n");

    if (np08_sdk_stop(&h03_loop)!=NP08_OK)
        return h03_fail("stop");
    printf("NP09H03|EVENT|name=stop|status=ok\n");

    if (!h03_late_attempt(0U)) return h03_fail("late_stop");
    printf("NP09H03|EVENT|name=late_stop|status=blocked|hits=1\n");

    if (np08_sdk_teardown(&h03_loop)!=NP08_RETIRED)
        return h03_fail("retire");
    printf("NP09H03|EVENT|name=retire|status=retired\n");

    if (!h03_late_attempt(1U)) return h03_fail("late_retire");
    printf("NP09H03|EVENT|name=late_retire|status=blocked|hits=1\n");

    printf("NP09H03|END|result=pass|hits=1\n");
    return 0;
}
