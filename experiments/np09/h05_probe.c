#include "h05_probe.h"
#include "../np08/sdk_owned_loop.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

ESP_EVENT_DEFINE_BASE(NP09_H05_SYNTHETIC_EVENT);

#define H05_STACK_BYTES 4096U
#define H05_TIMEOUT_MS  2000U
#define H05_ID          55

/* Gate semaphore: producer blocks inside real esp_event_post_to
 * after posts_in_flight++ until owner releases it. */
static SemaphoreHandle_t h05_gate;
static StaticSemaphore_t h05_gate_buf;
static atomic_bool h05_sdk_entered;
static atomic_bool h05_sdk_timeout;
static atomic_bool h05_gate_armed;
static bool h05_once;

/* Called from instrumented esp_event_post_to ONLY when
 * CONFIG_NP09_H05_SDK_WITNESS=y. At this point posts_in_flight
 * is already incremented — we are provably inside the SDK. */
void np09_h05_sdk_entered_hook(void) {
    if (!atomic_load_explicit(&h05_gate_armed, memory_order_acquire))
        return;
    atomic_store_explicit(&h05_sdk_entered, true, memory_order_release);
    if (xSemaphoreTake(h05_gate, pdMS_TO_TICKS(H05_TIMEOUT_MS)) != pdTRUE)
        atomic_store_explicit(&h05_sdk_timeout, true, memory_order_release);
}

static np06_session h05_session;
static np08_owner h05_owner;
static np08_sdk_loop h05_loop;

static TaskHandle_t h05_owner_handle;
static atomic_uint h05_callbacks;
static atomic_bool h05_wrong_task;

typedef struct {
    StaticTask_t tcb;
    StackType_t stack[H05_STACK_BYTES];
    TaskHandle_t handle;
    atomic_bool ready;
    atomic_int result;
    bool fail_post;
} h05_producer_state;

static h05_producer_state h05_prod;

static const tp_ticket h05_ticket = {
    .epoch = 1U, .serial = 5U, .owner_id = 55U
};

static void h05_callback(void *context, int32_t id) {
    (void)context;
    if (id != H05_ID || xTaskGetCurrentTaskHandle() != h05_owner_handle)
        atomic_store_explicit(&h05_wrong_task, true, memory_order_release);
    atomic_fetch_add_explicit(&h05_callbacks, 1U, memory_order_acq_rel);
}

static void h05_producer_task(void *arg) {
    h05_producer_state *p = (h05_producer_state *)arg;
    atomic_store_explicit(&p->ready, true, memory_order_release);
    /* Wait for owner notification to begin the SDK post. */
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const np08_status r = np08_sdk_post_bounded(
        &h05_loop, h05_ticket, (TickType_t)10U);
    atomic_store_explicit(&p->result, (int)r, memory_order_release);
    /* Signal completion and park. */
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    for (;;) (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

static int h05_fail(const char *stage) {
    printf("NP09H05|EVENT|name=%s|status=fail\n", stage);
    printf("NP09H05|END|result=fail\n");
    return -1;
}

static bool h05_wait_entered(void) {
    const TickType_t start = xTaskGetTickCount();
    const TickType_t limit = pdMS_TO_TICKS(H05_TIMEOUT_MS);
    while (!atomic_load_explicit(&h05_sdk_entered, memory_order_acquire)) {
        if ((TickType_t)(xTaskGetTickCount() - start) >= limit)
            return false;
        vTaskDelay(1U);
    }
    return true;
}

static bool h05_wait_producer_done(void) {
    const TickType_t start = xTaskGetTickCount();
    const TickType_t limit = pdMS_TO_TICKS(H05_TIMEOUT_MS);
    while (atomic_load_explicit(&h05_prod.result, memory_order_acquire) < 0) {
        if ((TickType_t)(xTaskGetTickCount() - start) >= limit)
            return false;
        vTaskDelay(1U);
    }
    return true;
}

int np09_h05_run(void) {
    printf("NP09H05|BEGIN|v=1|mode=real_sdk_witness|sdk=5.5.6\n");
    if (h05_once) return h05_fail("already_run");
    h05_once = true;
    h05_owner_handle = xTaskGetCurrentTaskHandle();
    if (!h05_owner_handle) return h05_fail("owner_handle");

    h05_gate = xSemaphoreCreateBinaryStatic(&h05_gate_buf);
    if (!h05_gate) return h05_fail("gate_create");

    atomic_init(&h05_sdk_entered, false);
    atomic_init(&h05_sdk_timeout, false);
    atomic_init(&h05_gate_armed, false);
    atomic_init(&h05_callbacks, 0U);
    atomic_init(&h05_wrong_task, false);
    atomic_init(&h05_prod.ready, false);
    atomic_init(&h05_prod.result, -1);

    if (np06_init(&h05_session) != NP06_OK ||
        np06_bind(&h05_session, h05_ticket, 0U, 2000U) != NP06_OK ||
        np08_init(&h05_owner, &h05_session, h05_ticket) != NP08_OK)
        return h05_fail("init");

    if (np08_sdk_open(&h05_loop, &h05_owner, NP09_H05_SYNTHETIC_EVENT,
                      H05_ID, h05_callback, NULL) != NP08_OK)
        return h05_fail("open");

    if (np06_worker_begin(&h05_session, h05_ticket) != NP06_OK)
        return h05_fail("worker_begin");

    printf("NP09H05|EVENT|name=init|status=ok\n");

    /* Create single producer pinned to core 1 (owner on core 0). */
    h05_prod.handle = xTaskCreateStaticPinnedToCore(
        h05_producer_task, "np09_h05", H05_STACK_BYTES,
        &h05_prod, tskIDLE_PRIORITY + 1U,
        h05_prod.stack, &h05_prod.tcb, 1);
    if (!h05_prod.handle) return h05_fail("create_task");

    /* Wait for producer to be ready. */
    {
        const TickType_t start = xTaskGetTickCount();
        while (!atomic_load_explicit(&h05_prod.ready, memory_order_acquire)) {
            if ((TickType_t)(xTaskGetTickCount() - start) >= pdMS_TO_TICKS(H05_TIMEOUT_MS))
                return h05_fail("producer_ready");
            vTaskDelay(1U);
        }
    }
    printf("NP09H05|EVENT|name=producer_ready|status=ok\n");

    /* Arm the SDK witness gate and tell producer to post. */
    atomic_store_explicit(&h05_gate_armed, true, memory_order_release);
    xTaskNotifyGive(h05_prod.handle);

    /* Wait for producer to reach the hook inside real esp_event_post_to. */
    if (!h05_wait_entered()) {
        /* Timeout: producer never entered SDK. Disarm and fail closed. */
        atomic_store_explicit(&h05_gate_armed, false, memory_order_release);
        xSemaphoreGive(h05_gate);
        return h05_fail("sdk_entered_timeout");
    }

    /* W03: Producer is provably inside esp_event_post_to. */
    printf("NP09H05|EVENT|name=sdk_entered|status=witnessed\n");

    /* W04: Lease must be held. */
    const uint32_t leases_at_enter = np08_lease_count(&h05_owner);
    if (leases_at_enter != 1U) {
        xSemaphoreGive(h05_gate);
        printf("NP09H05|EVENT|name=lease_check|leases=%lu|status=fail\n",
               (unsigned long)leases_at_enter);
        return h05_fail("lease_not_held");
    }
    printf("NP09H05|EVENT|name=lease_held|leases=1\n");

    /* W05: STOP while producer is inside SDK with held lease. */
    if (np06_worker_park(&h05_session, h05_ticket) != NP06_OK)
        { xSemaphoreGive(h05_gate); return h05_fail("park"); }
    if (np08_sdk_stop(&h05_loop) != NP08_OK)
        { xSemaphoreGive(h05_gate); return h05_fail("stop"); }
    printf("NP09H05|EVENT|name=stop|status=ok|phase=%u\n",
           (unsigned)np08_get_phase(&h05_owner));

    /* W06/W07: Teardown must return WAIT, no SDK unregister/delete. */
    np08_status td = np08_sdk_teardown(&h05_loop);
    if (td != NP08_WAIT) {
        printf("NP09H05|EVENT|name=teardown1|status=%d|expected=WAIT\n", (int)td);
        xSemaphoreGive(h05_gate);
        return h05_fail("teardown_not_wait");
    }
    printf("NP09H05|EVENT|name=teardown1|status=wait|leases=%lu\n",
           (unsigned long)np08_lease_count(&h05_owner));

    /* W08: Repeated teardown still WAIT. */
    for (unsigned n = 0; n < 5; ++n) {
        td = np08_sdk_teardown(&h05_loop);
        if (td != NP08_WAIT) {
            printf("NP09H05|EVENT|name=teardown_repeat|n=%u|status=%d\n", n, (int)td);
            xSemaphoreGive(h05_gate);
            return h05_fail("teardown_repeat_not_wait");
        }
    }
    printf("NP09H05|EVENT|name=teardown_repeat|count=5|status=wait\n");

    /* W13: New post after STOP must be BLOCKED. */
    {
        np08_status blocked = np08_sdk_post_bounded(&h05_loop, h05_ticket, 10U);
        if (blocked != NP08_BLOCKED) {
            xSemaphoreGive(h05_gate);
            return h05_fail("post_after_stop_not_blocked");
        }
    }
    printf("NP09H05|EVENT|name=post_after_stop|status=blocked\n");

    /* W09: Release the gate — producer continues through real SDK. */
    atomic_store_explicit(&h05_gate_armed, false, memory_order_release);
    xSemaphoreGive(h05_gate);
    printf("NP09H05|EVENT|name=gate_released\n");

    /* Wait for producer to complete SDK call. */
    if (!h05_wait_producer_done()) return h05_fail("producer_done_timeout");

    const np08_status prod_result =
        (np08_status)atomic_load_explicit(&h05_prod.result, memory_order_acquire);
    printf("NP09H05|EVENT|name=producer_done|result=%d\n", (int)prod_result);

    /* W10: Lease released after SDK return. */
    const uint32_t leases_after = np08_lease_count(&h05_owner);
    if (leases_after != 0U) {
        printf("NP09H05|EVENT|name=lease_after|leases=%lu|status=fail\n",
               (unsigned long)leases_after);
        return h05_fail("lease_not_released");
    }
    printf("NP09H05|EVENT|name=lease_released|leases=0\n");

    /* W14: Check for gate timeout. */
    if (atomic_load_explicit(&h05_sdk_timeout, memory_order_acquire)) {
        printf("NP09H05|EVENT|name=sdk_gate_timeout|status=fail_closed\n");
        printf("NP09H05|END|result=fail|reason=sdk_gate_timeout\n");
        return -1;
    }

    /* Dispatch any queued callback (SDK post may have enqueued one). */
    if (prod_result == NP08_OK) {
        const np08_status disp = np08_sdk_dispatch(&h05_loop);
        printf("NP09H05|EVENT|name=dispatch|status=%d|hits=%lu\n",
               (int)disp,
               (unsigned long)atomic_load_explicit(&h05_callbacks, memory_order_acquire));
    }

    /* W11: Final teardown. */
    td = np08_sdk_teardown(&h05_loop);
    const np08_phase final_phase = np08_get_phase(&h05_owner);
    printf("NP09H05|EVENT|name=teardown_final|status=%d|phase=%u\n",
           (int)td, (unsigned)final_phase);

    if (prod_result == NP08_OK) {
        /* W11: Success path → RETIRED. */
        if (td != NP08_RETIRED) return h05_fail("not_retired");
        printf("NP09H05|EVENT|name=retired|status=ok\n");
    } else if (prod_result == NP08_QUARANTINED) {
        /* W12: SDK error → QUARANTINED, no unregister. */
        if (td != NP08_QUARANTINED) return h05_fail("not_quarantined");
        printf("NP09H05|EVENT|name=quarantined|status=ok\n");
    } else {
        printf("NP09H05|EVENT|name=unexpected_result|value=%d\n", (int)prod_result);
        return h05_fail("unexpected_producer_result");
    }

    if (atomic_load_explicit(&h05_wrong_task, memory_order_acquire)) {
        printf("NP09H05|EVENT|name=wrong_callback_task|status=fail\n");
        return h05_fail("wrong_callback_task");
    }

    printf("NP09H05|END|result=pass|sdk_entered=1|leases_at_stop=1"
           "|teardown_wait=6|producer=%d|phase=%u\n",
           (int)prod_result, (unsigned)final_phase);
    return 0;
}
