/* Host-only pthread FreeRTOS double for the exact H03 C candidate.
 * Reuse the existing NP09 event mock, but intercept SDK post calls.
 * This does not verify actual FreeRTOS SMP scheduling. */
#define main np09_unused_h02_main
#define esp_event_post_to np09_h03_mock_original_esp_event_post_to
#include "host_probe_mock.c"
#undef esp_event_post_to
#undef main

#include "../h03_probe.h"

#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    unsigned count;
} notify_state;

static notify_state owner_n = {
    .mutex=PTHREAD_MUTEX_INITIALIZER, .cond=PTHREAD_COND_INITIALIZER
};
static notify_state worker_n = {
    .mutex=PTHREAD_MUTEX_INITIALIZER, .cond=PTHREAD_COND_INITIALIZER
};
static pthread_t worker_thread;
static _Thread_local int in_worker;
static TaskFunction_t worker_fn;
static void *worker_arg;
static unsigned owner_signal_index;
static unsigned command_index;
static atomic_uint sdk_post_calls;

static int fault(const char *mode) {
    const char *env=getenv("H03_MOCK_FAILURE");
    return env!=NULL && strcmp(env,mode)==0;
}

esp_err_t esp_event_post_to(esp_event_loop_handle_t loop,esp_event_base_t base,
                            int32_t id,const void *data,unsigned size,
                            TickType_t ticks) {
    atomic_fetch_add_explicit(&sdk_post_calls,1U,memory_order_relaxed);
    return np09_h03_mock_original_esp_event_post_to(
        loop,base,id,data,size,ticks);
}

static void *thread_start(void *unused) {
    (void)unused;
    in_worker=1;
    worker_fn(worker_arg);
    return NULL;
}

TaskHandle_t xTaskCreateStatic(TaskFunction_t fn,const char *name,
    uint32_t depth,void *arg,UBaseType_t priority,
    StackType_t *stack,StaticTask_t *tcb) {
    if (fn==NULL || name==NULL || depth<1024U || priority==0U ||
        stack==NULL || tcb==NULL || fault("create_task")) return NULL;
    worker_fn=fn; worker_arg=arg;
    if (pthread_create(&worker_thread,NULL,thread_start,NULL)!=0)
        return NULL;
    (void)pthread_detach(worker_thread);
    return (TaskHandle_t)&worker_n;
}

void xTaskNotifyGive(TaskHandle_t handle) {
    notify_state *target=NULL;
    if (handle==(TaskHandle_t)&owner_mark) {
        ++owner_signal_index;
        if ((fault("ready_timeout") && owner_signal_index==1U) ||
            (fault("late_stop_timeout") && owner_signal_index==2U) ||
            (fault("late_retire_timeout") && owner_signal_index==3U))
            return;
        target=&owner_n;
    } else if (handle==(TaskHandle_t)&worker_n) {
        ++command_index;
        if (fault("start_timeout") && command_index==1U)
            return;
        target=&worker_n;
    }
    if (!target) return;
    (void)pthread_mutex_lock(&target->mutex);
    target->count++;
    (void)pthread_cond_signal(&target->cond);
    (void)pthread_mutex_unlock(&target->mutex);
}

uint32_t ulTaskNotifyTake(int clear,TickType_t ticks) {
    notify_state *s=in_worker ? &worker_n : &owner_n;
    (void)pthread_mutex_lock(&s->mutex);
    while (s->count==0U) {
        if (ticks==portMAX_DELAY) {
            (void)pthread_cond_wait(&s->cond,&s->mutex);
        } else {
            /* Bounded failure scenarios fast on host; ordering unaffected. */
            struct timespec timeout;
            (void)clock_gettime(CLOCK_REALTIME,&timeout);
            timeout.tv_nsec+=60000000L;
            if (timeout.tv_nsec>=1000000000L) {
                timeout.tv_sec++;
                timeout.tv_nsec-=1000000000L;
            }
            if (pthread_cond_timedwait(&s->cond,&s->mutex,&timeout)==ETIMEDOUT)
                break;
        }
    }
    const unsigned was=s->count;
    if (was && clear) s->count=0U;
    else if (was) s->count--;
    (void)pthread_mutex_unlock(&s->mutex);
    return was;
}

int main(void) {
    fault_mode=getenv("NP09_MOCK_FAILURE");
    atomic_init(&sdk_post_calls,0U);
    const int rc=np09_h03_run();
    if (rc==0) {
        if (atomic_load_explicit(&sdk_post_calls,memory_order_relaxed)!=1U) {
            fprintf(stderr,"H03 SDK POST COUNT != 1\n");
            return 3;
        }
        if (mock.queued!=0U || mock.registered || mock.created) {
            fprintf(stderr,"H03 ESP SDK still active\n");
            return 4;
        }
    }
    return rc==0 ? 0 : 1;
}
