#include "../rtos_bridge.h"
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

static void test_hints_only(void)
{
    p5_rtos r={0};assert(p5_rtos_init(&r,0));
    assert(p5_rtos_post(&r,P3_HINT_GOT_IP));
    assert(p5_rtos_post(&r,P3_HINT_CONNECTED));
    assert(r.owner.model.drain.state==D_CLOSED);
    assert(p5_rtos_pump(&r,1).kind==P5_NONE);
    assert(r.owner.model.drain.state==D_CLOSED);
    assert(p5_request(&r.owner,2));
    assert(p5_rtos_pump(&r,1001).kind==P5_NONE);
    assert(p5_rtos_pump(&r,1002).kind==P5_CONNECT_INTENT);
    assert(p5_rtos_pump(&r,1003).kind==P5_NONE);
}
static void test_overflow_is_sticky(void)
{
    p5_rtos r={0};assert(p5_rtos_init(&r,0));
    for(unsigned i=0;i<P5_EVENTS_CAP;++i)
        assert(p5_rtos_post(&r,P3_HINT_GOT_IP));
    assert(!p5_rtos_post(&r,P3_HINT_GOT_IP));
    assert(atomic_load(&r.overflowed));
    assert(!p5_rtos_post(&r,P3_HINT_CONNECTED));
    assert(p5_rtos_pump(&r,1).kind==P5_FAULT_INTENT);
    assert(p5_status(&r.owner)==P5_FAULT);
    assert(p5_rtos_pump(&r,10000).kind==P5_FAULT_INTENT);
    assert(!p5_rtos_init(&r,10001));
}
static void test_bad_event_and_queue_failure(void)
{
    p5_rtos r={0};assert(p5_rtos_init(&r,0));
    assert(!p5_rtos_post(&r,(p3_hint_kind)99));
    assert(p5_rtos_pump(&r,1).kind==P5_FAULT_INTENT);
    p5_rtos r2={0};assert(p5_rtos_init(&r2,0));
    r2.queue_buffer.force_fail=true;
    assert(!p5_rtos_post(&r2,P3_HINT_CONNECTED));
    assert(p5_rtos_pump(&r2,1).kind==P5_FAULT_INTENT);
}
typedef struct {p5_rtos *r;unsigned accepted,failed;} producer;
static void *send_hints(void *arg)
{
    producer *p=arg;
    for(unsigned i=0;i<10000;++i) {
        if(p5_rtos_post(p->r,P3_HINT_GOT_IP)) ++p->accepted;
        else ++p->failed;
    }
    return NULL;
}
static void test_producer_race(void)
{
    p5_rtos r={0};assert(p5_rtos_init(&r,0));
    producer p[2]={{&r,0,0},{&r,0,0}};
    pthread_t th[2];
    assert(pthread_create(&th[0],NULL,send_hints,&p[0])==0);
    assert(pthread_create(&th[1],NULL,send_hints,&p[1])==0);
    for(unsigned i=0;i<2;++i)assert(pthread_join(th[i],NULL)==0);
    assert(p[0].accepted+p[1].accepted==P5_EVENTS_CAP);
    assert(p[0].failed+p[1].failed==20000-P5_EVENTS_CAP);
    assert(atomic_load(&r.overflowed));
    assert(p5_rtos_pump(&r,1).kind==P5_FAULT_INTENT);
    puts("P5_HOST_PRODUCERS_PASS posts=20000 capacity=16 atomic_overflow");
}
/* Concurrent task-context producer and one owner thread: tests our host
 * synchronization, not a bound on a real FreeRTOS owner task wakeup. */
static void test_concurrent_owner(void)
{
    p5_rtos r={0};assert(p5_rtos_init(&r,0));
    assert(p5_request(&r.owner,0));
    producer p[2]={{&r,0,0},{&r,0,0}};
    pthread_t th[2];
    assert(pthread_create(&th[0],NULL,send_hints,&p[0])==0);
    assert(pthread_create(&th[1],NULL,send_hints,&p[1])==0);
    for(uint64_t i=1;i<=3000;++i) {
        p5_action act=p5_rtos_pump(&r,i);
        if(act.kind==P5_FAULT_INTENT) break;
        /* Uncertain command dispatch is not executed in the model;
         * a timeout must cause a fatal condition by t=3001. */
    }
    for(unsigned i=0;i<2;++i)assert(pthread_join(th[i],NULL)==0);
    assert(p5_rtos_pump(&r,5000).kind==P5_FAULT_INTENT);
    assert(p5_status(&r.owner)==P5_FAULT);
    puts("P5_CONCURRENT_PUMP_PASS producers=2 owner=1 overflow-fatal");
}
int main(void)
{
    test_hints_only();
    test_overflow_is_sticky();
    test_bad_event_and_queue_failure();
    test_producer_race();
    test_concurrent_owner();
    puts("P5_RTOS_BRIDGE_HOST_PASS no actual FreeRTOS scheduler");
}
