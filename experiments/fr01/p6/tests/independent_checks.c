/* Independent matrix review. Different driver from test_lifecycle.c:
 * checks 4500 fresh models with three outcomes of an outstanding ticket.
 * No real I/O, no hardware scheduling. */
#include "../lifecycle.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>

int main(void)
{
    unsigned long checked=0;
    for(unsigned run=0;run<4500;++run) {
        p6_runtime r={0};
        assert(p6_init(&r,0));
        assert(p6_step(&r,0).kind==P5_NONE);
        assert(p5_request(&r.bridge.owner,0));
        for(uint64_t ms=100;ms<1000;ms+=100)
            assert(p6_step(&r,ms).kind==P5_NONE);
        assert(p6_step(&r,1000).kind==P5_CONNECT_INTENT);
        p5_connect_ack(&r.bridge.owner,true,1000);
        p3_ticket proof={0};
        assert(p5_probe_start(&r.bridge.owner,true,true,1000,&proof));
        assert(p5_probe_result(&r.bridge.owner,proof,true,true,1000));
        d_ticket t={0};
        assert(p6_mock_admit(&r,true,true,1000,&t));
        assert(r.active==r.bridge.owner.model.drain.active);
        assert(r.active==1);

        assert(p5_rtos_post(&r.bridge,P3_HINT_DISCONNECTED));
        p5_action action=p6_step(&r,1100);
        assert(action.kind==P5_CANCEL_INTENT);
        assert(action.ticket.serial==t.serial);
        assert(r.active==1); /* Cancel alone did not free resource. */
        assert(!p6_mock_retire(&r,(d_ticket){t.epoch,t.serial+1,t.slot},
                               true,1100));
        switch(run%3U) {
        case 0:
            assert(p6_mock_retire(&r,t,true,1100));
            assert(r.active==0);
            assert(r.bridge.owner.model.drain.state==D_DRAINED);
            assert(!p6_mock_retire(&r,t,true,1100));
            break;
        case 1:
            assert(!p6_mock_retire(&r,t,false,1100));
            assert(r.active==1);
            assert(r.bridge.owner.model.drain.state==D_BLOCKED);
            assert(p6_step(&r,1200).kind==P5_FAULT_INTENT);
            break;
        case 2:
            for(uint64_t ms=1200;ms<=6200;ms+=100)
                (void)p6_step(&r,ms);
            assert(r.bridge.owner.model.drain.state==D_BLOCKED);
            assert(r.active==1);
            assert(!p6_mock_retire(&r,t,true,6200));
            break;
        }
        if(r.terminal)
            assert(p6_step(&r,6500).kind==P5_FAULT_INTENT);
        assert(pthread_mutex_destroy(&r.bridge.queue_buffer.mutex)==0);
        checked+=3;
    }
    printf("P6_INDEPENDENT_LIFECYCLE_PASS checked=%lu variants=4500\n",checked);
    return 0;
}
