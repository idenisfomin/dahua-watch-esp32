#include "hil_probe.h"

#include "../np08/sdk_owned_loop.h"

#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

ESP_EVENT_DEFINE_BASE(NP09_SYNTHETIC_EVENT);

#define NP09_EVENT_ID 7
#define NP09_EXPECTED_HITS 1U

/* Boot-lifetime storage; NEVER freed on error. */
static np06_session np09_worker;
static np08_owner np09_owner;
static np08_sdk_loop np09_loop;

typedef struct {
    TaskHandle_t expected_task;
    uint32_t hits;
    bool wrong_owner;
} np09_callback_state;
static np09_callback_state np09_callback_data;

static void np09_emit_metrics(const char *stage) {
    const uint32_t internal=esp_get_free_internal_heap_size();
    const uint32_t total=esp_get_free_heap_size();
    const uint32_t minimum=esp_get_minimum_free_heap_size();
    const size_t largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    /* Espressif's FreeRTOS task.h specifies this value in BYTES. */
    const unsigned stack_free=(unsigned)uxTaskGetStackHighWaterMark(NULL);
    printf("NP09|METRIC|stage=%s|heap_internal=%lu|heap_total=%lu|"
           "heap_min_total=%lu|largest_internal=%zu|stack_free=%u\n",
           stage,(unsigned long)internal,(unsigned long)total,
           (unsigned long)minimum,largest,stack_free);
}
static void np09_callback(void *context,int32_t id) {
    np09_callback_state *s=(np09_callback_state *)context;
    if(s==NULL || id!=NP09_EVENT_ID) return;
    if(xTaskGetCurrentTaskHandle()!=s->expected_task)
        s->wrong_owner=true;
    ++s->hits;
}
static int np09_failure(const char *stage) {
    /* Never tear down a potentially referenced SDK object after error.
     * Context stays static; test is one-shot until reboot. */
    printf("NP09|EVENT|name=%s|status=fail\n",stage);
    printf("NP09|END|result=fail|hits=%lu\n",
           (unsigned long)np09_callback_data.hits);
    return -1;
}

int np09_hil_run(void) {
    const tp_ticket ticket={.epoch=1U,.serial=1U,.owner_id=99U};

    printf("NP09|BEGIN|v=1|run=single_loop|sdk=5.5.6\n");
    np09_emit_metrics("before");

    np09_callback_data.expected_task=xTaskGetCurrentTaskHandle();
    np09_callback_data.hits=0U;
    np09_callback_data.wrong_owner=false;

    if(np06_init(&np09_worker)!=NP06_OK ||
       np06_bind(&np09_worker,ticket,0U,2000U)!=NP06_OK ||
       np08_init(&np09_owner,&np09_worker,ticket)!=NP08_OK)
        return np09_failure("init");

    if(np08_sdk_open(&np09_loop,&np09_owner,NP09_SYNTHETIC_EVENT,
                     NP09_EVENT_ID,np09_callback,
                     &np09_callback_data)!=NP08_OK)
        return np09_failure("open");
    printf("NP09|EVENT|name=open|status=ok\n");

    /* This is only a SYNTHETIC safe point. No actual worker task exists. */
    if(np06_worker_begin(&np09_worker,ticket)!=NP06_OK)
        return np09_failure("worker_begin");
    if(np08_sdk_post(&np09_loop,ticket)!=NP08_OK)
        return np09_failure("post");
    printf("NP09|EVENT|name=post|status=ok\n");

    if(np08_sdk_dispatch(&np09_loop)!=NP08_OK ||
       np09_callback_data.hits!=NP09_EXPECTED_HITS ||
       np09_callback_data.wrong_owner)
        return np09_failure("dispatch");
    printf("NP09|EVENT|name=dispatch|status=ok|hits=%lu|callback_owner=1\n",
           (unsigned long)np09_callback_data.hits);

    if(np06_worker_park(&np09_worker,ticket)!=NP06_OK)
        return np09_failure("park");
    printf("NP09|EVENT|name=park|status=ok\n");

    if(np08_sdk_stop(&np09_loop)!=NP08_OK)
        return np09_failure("stop");
    printf("NP09|EVENT|name=stop|status=ok\n");

    if(np08_sdk_teardown(&np09_loop)!=NP08_RETIRED)
        return np09_failure("retire");
    printf("NP09|EVENT|name=retire|status=retired\n");

    np09_emit_metrics("after");
    printf("NP09|END|result=pass|hits=%lu\n",
           (unsigned long)np09_callback_data.hits);

    /* Passing this scoped synthetic check is NOT FreeRTOS join,
     * a verified callback quiescence witness, or TLS release. */
    return 0;
}
