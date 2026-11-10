/* H04 isolated multi-producer pthread/SDK fake; no hardware or real RTOS. */
#define _POSIX_C_SOURCE 200809L
#include "../h04_probe.h"
#include "esp_event.h"
#include "esp_cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include <stdatomic.h>
#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *failure;
static bool inject(const char *s) {return failure && strcmp(failure,s)==0;}
static _Thread_local int worker_idx=-1;
static _Thread_local int worker_core=-1;
static int owner_marker, wrong_marker, instance_marker;
static atomic_uint sdk_posts;
static atomic_uint sdk_dispatch_calls;

typedef struct {
    esp_event_handler_t callback;
    void *context;
    esp_event_base_t base;
    int32_t id;
    unsigned queued, max_queued;
    int created, registered, in_callback;
} fake_loop;
static fake_loop mock;
static pthread_mutex_t queue_mutex=PTHREAD_MUTEX_INITIALIZER;

esp_err_t esp_event_loop_create(const esp_event_loop_args_t *a,
                                esp_event_loop_handle_t *out) {
    if (!a || !out || a->queue_size!=8 || a->task_name ||
        inject("create"))return ESP_FAIL;
    mock.created=1;*out=&mock;return ESP_OK;
}
esp_err_t esp_event_handler_instance_register_with(
        esp_event_loop_handle_t l,esp_event_base_t base,int32_t id,
        esp_event_handler_t cb,void *context,esp_event_handler_instance_t *out) {
    if (l!=&mock || !mock.created || !base || id!=9 || !cb || !context ||
        !out || inject("register"))return ESP_FAIL;
    mock.callback=cb;mock.context=context;mock.base=base;mock.id=id;
    mock.registered=1;*out=&instance_marker;return ESP_OK;
}
esp_err_t esp_event_post_to(esp_event_loop_handle_t l,esp_event_base_t base,
        int32_t id,const void *data,unsigned size,TickType_t ticks) {
    if (l!=&mock || !mock.registered || base!=mock.base || id!=mock.id ||
        data || size || ticks!=10U || inject("post") || inject("sdk_timeout"))return ESP_FAIL;
    pthread_mutex_lock(&queue_mutex);
    if (mock.queued>=8) {
        pthread_mutex_unlock(&queue_mutex);return ESP_FAIL;
    }
    ++mock.queued;
    if (mock.max_queued<mock.queued)mock.max_queued=mock.queued;
    atomic_fetch_add_explicit(&sdk_posts,1,memory_order_relaxed);
    pthread_mutex_unlock(&queue_mutex);
    return ESP_OK;
}
esp_err_t esp_event_loop_run(esp_event_loop_handle_t l,TickType_t ticks) {
    if (l!=&mock || ticks!=0 || inject("dispatch"))return ESP_FAIL;
    atomic_fetch_add_explicit(&sdk_dispatch_calls,1U,memory_order_relaxed);
    /* Installed ESP-IDF esp_event_loop_run(0) processes at most one event. */
    pthread_mutex_lock(&queue_mutex);
    const bool has_event=mock.queued>0U;
    if (has_event)--mock.queued;
    pthread_mutex_unlock(&queue_mutex);
    if (!has_event)return ESP_OK;
    if (!mock.callback)return ESP_FAIL;
    if (inject("drop_callback"))return ESP_OK;
    mock.in_callback=1;
    mock.callback(mock.context,mock.base,mock.id,NULL);
    mock.in_callback=0;
    return ESP_OK;
}
esp_err_t esp_event_handler_instance_unregister_with(
    esp_event_loop_handle_t l,esp_event_base_t base,int32_t id,
    esp_event_handler_instance_t instance) {
    if (l!=&mock || base!=mock.base || id!=mock.id ||
        instance!=&instance_marker || !mock.registered ||
        inject("unregister"))return ESP_FAIL;
    mock.registered=0;return ESP_OK;
}
esp_err_t esp_event_loop_delete(esp_event_loop_handle_t l) {
    if (l!=&mock || !mock.created || mock.registered || mock.queued ||
        inject("delete"))return ESP_FAIL;
    mock.created=0;return ESP_OK;
}

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    unsigned count;
} notify;
typedef struct {
    notify notify_state;
    TaskFunction_t fn;
    void *arg;
    int core;
    int idx;
    pthread_t pthread;
} fake_task;
static fake_task tasks[4];
static unsigned created_count;
static atomic_uint sent_commands[4];
static struct timespec started;

TaskHandle_t xTaskGetCurrentTaskHandle(void) {
    if (mock.in_callback && inject("wrong_task"))return &wrong_marker;
    return worker_idx<0 ? &owner_marker : (TaskHandle_t)&tasks[worker_idx];
}
int esp_cpu_get_core_id(void) {
    if (inject("wrong_core") && worker_idx==1)return 3;
    return worker_core;
}
static void *start_task(void *ctx) {
    fake_task *t=(fake_task *)ctx;
    worker_idx=t->idx;worker_core=t->core;
    if (!inject("never_ready") || t->idx!=1)t->fn(t->arg);
    return NULL;
}
TaskHandle_t xTaskCreateStaticPinnedToCore(
    TaskFunction_t fn,const char *name,uint32_t depth,void *arg,
    UBaseType_t priority,StackType_t *stack,StaticTask_t *tcb,
    const BaseType_t core) {
    if (!fn || !name || depth<1024 || !arg || !priority || !stack ||
        !tcb || (core!=0 && core!=1) || created_count>=4 ||
        (inject("create_task") && created_count==2))return NULL;
    fake_task *t=&tasks[created_count];
    t->fn=fn;t->arg=arg;t->core=core;t->idx=(int)created_count;
    pthread_mutex_init(&t->notify_state.mutex,NULL);
    pthread_cond_init(&t->notify_state.cond,NULL);
    ++created_count;
    if (pthread_create(&t->pthread,NULL,start_task,t)!=0)return NULL;
    pthread_detach(t->pthread);
    return t;
}
void xTaskNotifyGive(TaskHandle_t handle) {
    if (!handle)return;
    fake_task *t=(fake_task *)handle;
    if (t<tasks || t>=tasks+4)return;
    const unsigned cmd=atomic_fetch_add_explicit(
        &sent_commands[t->idx],1U,memory_order_relaxed)+1U;
    if ((inject("drop_wave_ack") && t->idx==1 && cmd==3) ||
        (inject("drop_late_ack") && t->idx==2 && cmd==9))return;
    pthread_mutex_lock(&t->notify_state.mutex);
    ++t->notify_state.count;
    pthread_cond_signal(&t->notify_state.cond);
    pthread_mutex_unlock(&t->notify_state.mutex);
}
uint32_t ulTaskNotifyTake(int clear,TickType_t ticks) {
    if (worker_idx<0)return 0;
    notify *n=&tasks[worker_idx].notify_state;
    pthread_mutex_lock(&n->mutex);
    while (!n->count) {
        if (ticks==portMAX_DELAY)
            pthread_cond_wait(&n->cond,&n->mutex);
        else break;
    }
    const unsigned count=n->count;
    if (count)n->count=clear?0:count-1;
    pthread_mutex_unlock(&n->mutex);
    return count;
}
TickType_t xTaskGetTickCount(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (TickType_t)((now.tv_sec-started.tv_sec)*1000L+
            (now.tv_nsec-started.tv_nsec)/1000000L);
}
void vTaskDelay(TickType_t ticks) {
    struct timespec delay={0,1000000L};
    if (ticks)nanosleep(&delay,NULL);
}
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t task) {
    (void)task;return 2048;
}
int main(void) {
    failure=getenv("H04_MOCK_FAILURE");
    clock_gettime(CLOCK_MONOTONIC,&started);
    atomic_init(&sdk_posts,0);
    atomic_init(&sdk_dispatch_calls,0);
    const int rc=np09_h04_run();
    if (rc==0) {
        const unsigned posts=atomic_load_explicit(
            &sdk_posts,memory_order_relaxed);
        const unsigned runs=atomic_load_explicit(&sdk_dispatch_calls,
                                                 memory_order_relaxed);
        if (posts!=32 || runs!=32 || mock.max_queued!=4 || mock.queued ||
            mock.registered || mock.created) {
            fprintf(stderr,"BAD_SDK_POSTS=%u SDK_RUNS=%u MAX_QUEUE=%u\n",
                    posts,runs,mock.max_queued);
            return 3;
        }
    }
    return rc==0 ? 0 : 1;
}
