/* Multi-thread producer simulation with explicit mutex OWNER serialization.
 * TSan checks this wrapper only, not FreeRTOS queue and callback execution. */
#include "../coordinator.h"
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static p4_coord shared;
static p3_ticket probe;
static d_ticket work;
static uint64_t now_ms;
static unsigned long operations;

static void *worker(void *arg)
{
    uintptr_t id=(uintptr_t)arg;
    for(unsigned i=0;i<2000;++i) {
        assert(pthread_mutex_lock(&lock)==0);
        uint64_t now=++now_ms;
        unsigned op=(unsigned)((i+id*3)%10);
        switch(op) {
        case 0:(void)p4_begin(&shared,now);break;
        case 1:p4_hint(&shared,P3_HINT_CONNECTED,now);break;
        case 2:(void)p4_probe_start(&shared,true,true,now,&probe);break;
        case 3:(void)p4_probe_result(&shared,probe,true,true,now);break;
        case 4:(void)p4_admit(&shared,true,true,now,&work);break;
        case 5:p4_hint(&shared,P3_HINT_GOT_IP,now);break;
        case 6:p4_complete(&shared,work,true,now);break;
        case 7:p4_hint(&shared,P3_HINT_DISCONNECTED,now);break;
        case 8:{d_ticket ticket;(void)p4_cancel_next(&shared,now,&ticket);}break;
        case 9:p4_tick(&shared,now);break;
        }
        assert(shared.drain.active<=P2_SLOTS);
        if(shared.drain.state==D_OPEN)
            assert(shared.freshness.state==P3_PROVEN);
        ++operations;
        assert(pthread_mutex_unlock(&lock)==0);
    }
    return NULL;
}
int main(void)
{
    p4_init(&shared,0);
    pthread_t threads[2];
    for(uintptr_t i=0;i<2;++i)
        assert(pthread_create(&threads[i],NULL,worker,(void *)i)==0);
    for(unsigned i=0;i<2;++i)
        assert(pthread_join(threads[i],NULL)==0);
    assert(operations==4000);
    assert(pthread_mutex_destroy(&lock)==0);
    puts("P4_SERIALIZED_PTHREADS_PASS operations=4000 mutex-protected owner only");
    return 0;
}
