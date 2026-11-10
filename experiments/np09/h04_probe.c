#include "h04_probe.h"
#include "../np08/sdk_owned_loop.h"
#include "esp_event.h"
#include "esp_cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

ESP_EVENT_DEFINE_BASE(NP09_H04_SYNTHETIC_EVENT);

#define H04_PRODUCERS 4U
#define H04_ROUNDS 8U
#define H04_STACK_BYTES 4096U
#define H04_TIMEOUT_MS 2000U
#define H04_ID 9

typedef struct {
    unsigned index;
    StaticTask_t tcb;
    StackType_t stack[H04_STACK_BYTES];
    TaskHandle_t handle;
    atomic_uint ready;
    atomic_uint ack;
    atomic_int result;
    atomic_int core;
} h04_producer_state;

static h04_producer_state h04_tasks[H04_PRODUCERS];
static np06_session h04_session;
static np08_owner h04_owner;
static np08_sdk_loop h04_loop;
static TaskHandle_t h04_owner_handle;
static atomic_uint h04_callbacks;
static atomic_bool h04_wrong_callback_task;
static bool h04_once;

static const tp_ticket h04_ticket={
    .epoch=1U,.serial=4U,.owner_id=99U
};

static void h04_callback(void *context,int32_t id) {
    (void)context;
    if (id!=H04_ID || xTaskGetCurrentTaskHandle()!=h04_owner_handle)
        atomic_store_explicit(&h04_wrong_callback_task,true,memory_order_release);
    atomic_fetch_add_explicit(&h04_callbacks,1U,memory_order_acq_rel);
}

static void h04_producer(void *arg) {
    h04_producer_state *const p=(h04_producer_state *)arg;
    /* Atomic ready is release-published. Owner never touches this state
     * after a timeout; the TCB, stack and loop live until device reboot. */
    atomic_store_explicit(&p->ready,1U,memory_order_release);
    for (unsigned wave=1U;wave<=H04_ROUNDS+1U;++wave) {
        const uint32_t n=ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        if (n!=1U) {
            atomic_store_explicit(&p->result,(int)NP08_INVALID,memory_order_release);
        } else {
            atomic_store_explicit(&p->core,esp_cpu_get_core_id(),memory_order_release);
            const np08_status r=np08_sdk_post_bounded(
                &h04_loop,h04_ticket,(TickType_t)10U);
            atomic_store_explicit(&p->result,(int)r,memory_order_release);
        }
        atomic_store_explicit(&p->ack,wave,memory_order_release);
    }
    /* Deliberately no task exit/join or vTaskDelete: context remains static. */
    for (;;) (void)ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
}

static int h04_fail(const char *stage) {
    printf("NP09H04|EVENT|name=%s|status=fail\n",stage);
    printf("NP09H04|END|result=fail\n");
    return -1;
}

/* Bounded numeric diagnostics on failure ONLY. Do not claim HIL PASS. */
static void h04_diagnose(const char *stage,unsigned wave) {
    unsigned ack[H04_PRODUCERS];
    int result[H04_PRODUCERS], core[H04_PRODUCERS];
    for (unsigned i=0;i<H04_PRODUCERS;++i) {
        ack[i]=atomic_load_explicit(&h04_tasks[i].ack,memory_order_acquire);
        result[i]=atomic_load_explicit(&h04_tasks[i].result,memory_order_acquire);
        core[i]=atomic_load_explicit(&h04_tasks[i].core,memory_order_acquire);
    }
    printf("NP09H04|DIAG|stage=%s|wave=%u"
           "|ack=%u,%u,%u,%u|result=%d,%d,%d,%d"
           "|core=%d,%d,%d,%d|leases=%lu|hits=%lu|phase=%u\n",
           stage,wave,ack[0],ack[1],ack[2],ack[3],
           result[0],result[1],result[2],result[3],
           core[0],core[1],core[2],core[3],
           (unsigned long)np08_lease_count(&h04_owner),
           (unsigned long)atomic_load_explicit(&h04_callbacks,memory_order_acquire),
           (unsigned)np08_get_phase(&h04_owner));
}

static bool h04_ready(void) {
    const TickType_t started=xTaskGetTickCount();
    const TickType_t limit=pdMS_TO_TICKS(H04_TIMEOUT_MS);
    for (;;) {
        bool all=true;
        for (unsigned i=0;i<H04_PRODUCERS;++i) {
            if (atomic_load_explicit(&h04_tasks[i].ready,memory_order_acquire)!=1U)
                all=false;
        }
        if (all) return true;
        if ((TickType_t)(xTaskGetTickCount()-started)>=limit) return false;
        vTaskDelay(1U);
    }
}

static bool h04_wait_wave(unsigned wave,np08_status expected) {
    const TickType_t started=xTaskGetTickCount();
    const TickType_t limit=pdMS_TO_TICKS(H04_TIMEOUT_MS);
    for (;;) {
        bool all=true;
        for (unsigned i=0;i<H04_PRODUCERS;++i) {
            const unsigned ack=atomic_load_explicit(&h04_tasks[i].ack,
                                                     memory_order_acquire);
            if (ack>wave) return false; /* impossible future/stale ACK */
            if (ack<wave) { all=false;continue; }
            if (atomic_load_explicit(&h04_tasks[i].result,memory_order_acquire)
                    !=(int)expected)
                return false;
            if (atomic_load_explicit(&h04_tasks[i].core,memory_order_acquire)
                    !=(int)(i%2U))
                return false;
        }
        if (all) return true;
        if ((TickType_t)(xTaskGetTickCount()-started)>=limit) return false;
        vTaskDelay(1U);
    }
}

int np09_h04_run(void) {
    printf("NP09H04|BEGIN|v=1|mode=round_robin|sdk=5.5.6\n");
    if (h04_once) return h04_fail("already_run");
    h04_once=true;
    h04_owner_handle=xTaskGetCurrentTaskHandle();
    if (!h04_owner_handle) return h04_fail("owner_handle");
    atomic_init(&h04_callbacks,0U);
    atomic_init(&h04_wrong_callback_task,false);
    if (np06_init(&h04_session)!=NP06_OK ||
        np06_bind(&h04_session,h04_ticket,0U,2000U)!=NP06_OK ||
        np08_init(&h04_owner,&h04_session,h04_ticket)!=NP08_OK)
        return h04_fail("init");
    if (np08_sdk_open(&h04_loop,&h04_owner,NP09_H04_SYNTHETIC_EVENT,
                      H04_ID,h04_callback,NULL)!=NP08_OK)
        return h04_fail("open");
    if (np06_worker_begin(&h04_session,h04_ticket)!=NP06_OK)
        return h04_fail("worker_begin");
    for (unsigned i=0;i<H04_PRODUCERS;++i) {
        h04_tasks[i].index=i;
        atomic_init(&h04_tasks[i].ready,0U);
        atomic_init(&h04_tasks[i].ack,0U);
        atomic_init(&h04_tasks[i].result,-1);
        atomic_init(&h04_tasks[i].core,-1);
        h04_tasks[i].handle=xTaskCreateStaticPinnedToCore(
             h04_producer,"np09_h04",H04_STACK_BYTES,
             &h04_tasks[i],tskIDLE_PRIORITY+1U,
             h04_tasks[i].stack,&h04_tasks[i].tcb,(BaseType_t)(i%2U));
        if (!h04_tasks[i].handle) return h04_fail("create_task");
    }
    if (!h04_ready()) return h04_fail("ready");
    printf("NP09H04|EVENT|name=ready|producers=4|cores=2\n");

    for (unsigned wave=1;wave<=H04_ROUNDS;++wave) {
        for (unsigned i=0;i<H04_PRODUCERS;++i)
            xTaskNotifyGive(h04_tasks[i].handle);
        if (!h04_wait_wave(wave,NP08_OK)) {
            h04_diagnose("wave_ack",wave);
            return h04_fail("wave_ack");
        }
        /* ESP-IDF 5.5.6 esp_event_loop_run(...,0) handles AT MOST ONE
         * queue entry. Never assume SDK ESP_OK means the queue is drained.
         * Require exactly one new owner callback for each bounded call. */
        for (unsigned item=1U;item<=H04_PRODUCERS;++item) {
            const unsigned expected=(wave-1U)*H04_PRODUCERS+item;
            if (np08_sdk_dispatch(&h04_loop)!=NP08_OK ||
                atomic_load_explicit(&h04_callbacks,memory_order_acquire)
                    !=expected ||
                atomic_load_explicit(&h04_wrong_callback_task,memory_order_acquire))
                return h04_fail("dispatch");
        }
        printf("NP09H04|EVENT|name=wave|n=%u|accepted=%u|hits=%u|rejected=0\n",
               wave,wave*H04_PRODUCERS,wave*H04_PRODUCERS);
    }

    if (np06_worker_park(&h04_session,h04_ticket)!=NP06_OK)
        return h04_fail("park");
    printf("NP09H04|EVENT|name=park|status=ok\n");
    if (np08_sdk_stop(&h04_loop)!=NP08_OK ||
        np08_lease_count(&h04_owner)!=0U)
        return h04_fail("stop");
    printf("NP09H04|EVENT|name=stop|status=ok|leases=0\n");
    for (unsigned i=0;i<H04_PRODUCERS;++i)
        xTaskNotifyGive(h04_tasks[i].handle);
    if (!h04_wait_wave(H04_ROUNDS+1U,NP08_BLOCKED) ||
        atomic_load_explicit(&h04_callbacks,memory_order_acquire)
            !=H04_PRODUCERS*H04_ROUNDS ||
        np08_lease_count(&h04_owner)!=0U) {
        h04_diagnose("late",H04_ROUNDS+1U);
        return h04_fail("late");
    }
    printf("NP09H04|EVENT|name=late|status=blocked|count=4|hits=32\n");
    if (np08_sdk_teardown(&h04_loop)!=NP08_RETIRED)
        return h04_fail("retire");
    printf("NP09H04|EVENT|name=retire|status=retired\n");
    printf("NP09H04|END|result=pass|accepted=32|rejected=4|hits=32|cores=2\n");
    return 0;
}
