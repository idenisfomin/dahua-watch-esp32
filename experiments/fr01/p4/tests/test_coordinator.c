#include "../coordinator.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static p4_coord new_owner(void)
{
    p4_coord o={0};
    p4_init(&o,0);
    assert(o.initialized);
    assert(o.freshness.state==P3_OFFLINE);
    assert(o.drain.state==D_CLOSED);
    return o;
}
static p3_ticket proof(p4_coord *o, uint64_t when)
{
    p3_ticket t={0};
    assert(p4_begin(o,when));
    p4_hint(o,P3_HINT_GOT_IP,when);
    assert(p4_probe_start(o,true,true,when+1,&t));
    assert(p4_probe_result(o,t,true,true,when+2));
    assert(o->drain.state==D_OPEN);
    assert(o->freshness.state==P3_PROVEN);
    return t;
}
static void expiry_and_reconnect(void)
{
    p4_coord o=new_owner();
    d_ticket a={0},cancel={0},b={0};
    p3_ticket first=proof(&o,1);
    assert(p4_admit(&o,true,true,4,&a));
    assert(o.drain.active==1);
    /* P3 lease ends at t=3+15000. At that instant P4 must revoke
     * before any new admission, even with true snapshot inputs. */
    assert(!p4_admit(&o,true,true,15003,&b));
    assert(o.freshness.state==P3_OFFLINE);
    assert(o.drain.state==D_DRAINING);
    assert(o.drain.active==1);
    assert(p4_cancel_next(&o,15004,&cancel));
    assert(cancel.epoch==a.epoch&&cancel.serial==a.serial);
    assert(!p4_cancel_next(&o,15005,&b));
    p4_complete(&o,a,true,15006);
    assert(o.drain.state==D_DRAINED&&o.drain.active==0);
    assert(!p4_probe_result(&o,first,true,true,15007));
    p3_ticket second=proof(&o,15008);
    assert(second.epoch!=first.epoch);
    assert(p4_admit(&o,true,true,15011,&b));
    p4_complete(&o,a,true,15012);
    assert(o.drain.active==1);
    p4_hint(&o,P3_HINT_DISCONNECTED,15013);
    assert(o.drain.state==D_DRAINING);
    p4_complete(&o,b,true,15014);
    assert(o.drain.state==D_DRAINED);
}
static void stale_and_negative_events(void)
{
    p4_coord o=new_owner();
    p4_hint(&o,P3_HINT_GOT_IP,0);
    p4_hint(&o,P3_HINT_CONNECTED,0);
    d_ticket ticket={0};
    assert(!p4_admit(&o,true,true,0,&ticket));
    assert(p4_begin(&o,1));
    p3_ticket old={0},next={0};
    assert(p4_probe_start(&o,true,true,2,&old));
    p4_hint(&o,P3_HINT_DISCONNECTED,3);
    p4_hint(&o,P3_HINT_GOT_IP,4);
    assert(!p4_probe_result(&o,old,true,true,5));
    assert(o.drain.state!=D_OPEN);
    assert(p4_begin(&o,6));
    assert(p4_probe_start(&o,true,true,7,&next));
    assert(!p4_probe_result(&o,old,true,true,8));
    assert(p4_probe_result(&o,next,true,true,9));
    assert(!p4_admit(&o,true,false,10,&ticket));
    assert(o.drain.state!=D_OPEN);
    assert(o.freshness.state==P3_OFFLINE);
    assert(!p4_admit(&o,true,true,11,&ticket));
    (void)proof(&o,12);
    assert(!p4_admit(&o,false,true,15,&ticket));
    assert(o.drain.state!=D_OPEN);
}
static void fail_stop(void)
{
    p4_coord o=new_owner();
    (void)proof(&o,1);
    d_ticket ticket={0}, cancelled={0};
    assert(p4_admit(&o,true,true,4,&ticket));
    p4_hint(&o,P3_HINT_QUEUE_FAULT,5);
    assert(o.freshness.state==P3_QUARANTINED);
    assert(o.drain.state==D_DRAINING);
    assert(p4_cancel_next(&o,6,&cancelled));
    p4_complete(&o,ticket,true,7);
    assert(o.drain.state==D_DRAINED);
    assert(!p4_begin(&o,8));
    p4_init(&o,9);
    assert(!p4_begin(&o,10));

    o=new_owner(); (void)proof(&o,1);
    assert(p4_admit(&o,true,true,4,&ticket));
    p4_hint(&o,P3_HINT_LOST_IP,5);
    p4_complete(&o,ticket,false,6);
    assert(o.drain.state==D_BLOCKED);
    assert(o.freshness.state==P3_QUARANTINED);
    assert(!p4_begin(&o,100000));

    o=new_owner();(void)proof(&o,1);
    assert(p4_admit(&o,true,true,4,&ticket));
    p4_hint(&o,P3_HINT_DISCONNECTED,5);
    p4_tick(&o,5005);
    assert(o.drain.state==D_BLOCKED);
    assert(!p4_admit(&o,true,true,5006,&ticket));
    assert(o.freshness.state==P3_QUARANTINED);

    o=new_owner();(void)proof(&o,1);
    p4_tick(&o,200);
    p4_tick(&o,199);
    assert(o.freshness.state==P3_QUARANTINED);
    assert(o.drain.state!=D_OPEN);
}
static void bounded_and_limits(void)
{
    p4_coord o=new_owner();(void)proof(&o,1);
    d_ticket t[P2_SLOTS+1];
    for(unsigned i=0;i<P2_SLOTS;++i)
        assert(p4_admit(&o,true,true,4+i,&t[i]));
    assert(o.drain.active==P2_SLOTS);
    assert(!p4_admit(&o,true,true,20,&t[P2_SLOTS]));
    p4_tick(&o,15003);
    assert(o.drain.state==D_DRAINING);
    assert(!p4_admit(&o,true,true,15003,&t[P2_SLOTS]));
    for(unsigned i=0;i<P2_SLOTS;++i) {
        d_ticket c;
        assert(p4_cancel_next(&o,15004+i,&c));
    }
    assert(!p4_cancel_next(&o,15012,&t[P2_SLOTS]));
    for(unsigned i=0;i<P2_SLOTS;++i)
        p4_complete(&o,t[i],true,15013+i);
    assert(o.drain.state==D_DRAINED);
}
static void silent_loss_limit(void)
{
    p4_coord o=new_owner();(void)proof(&o,1);
    /* An actual AP disappears without observable hints, but a future
     * SDK adapter still falsely reports true snapshots. Model cannot
     * guarantee physical connectivity: intentionally detect limitation. */
    d_ticket t={0};
    assert(p4_admit(&o,true,true,4,&t));
    assert(o.drain.active==1);
    p4_tick(&o,15003);
    assert(o.drain.state==D_DRAINING);
    puts("P4_SILENT_LOSS_LIMIT_REPRODUCED prechecks are not end-to-end proof");
}
static uint32_t next(uint32_t *rng)
{
    *rng^=*rng<<13;
    *rng^=*rng>>17;
    *rng^=*rng<<5;
    return *rng;
}
static void randomized(void)
{
    uint32_t rng=UINT32_C(0x9f72f65b);
    unsigned long steps=0;
    for(unsigned run=0;run<2000;++run) {
        p4_coord o=new_owner();
        p3_ticket pt={0}, stale={0};
        d_ticket dt={0}, retired={0};
        uint64_t now=0;
        for(unsigned i=0;i<150;++i) {
            uint32_t x=next(&rng);
            now+=1+(x&63);
            switch(x%13) {
            case 0:(void)p4_begin(&o,now);break;
            case 1:p4_hint(&o,P3_HINT_GOT_IP,now);break;
            case 2:p4_hint(&o,P3_HINT_CONNECTED,now);break;
            case 3:p4_hint(&o,P3_HINT_DISCONNECTED,now);break;
            case 4:p4_hint(&o,P3_HINT_LOST_IP,now);break;
            case 5:stale=pt;(void)p4_probe_start(&o,true,true,now,&pt);break;
            case 6:(void)p4_probe_result(&o,pt,true,true,now);break;
            case 7:(void)p4_probe_result(&o,stale,true,true,now);break;
            case 8:retired=dt;(void)p4_admit(&o,true,true,now,&dt);break;
            case 9:p4_complete(&o,dt,true,now);break;
            case 10:p4_complete(&o,retired,true,now);break;
            case 11:{d_ticket c;(void)p4_cancel_next(&o,now,&c);}break;
            case 12:p4_tick(&o,now);break;
            }
            assert(o.drain.active<=P2_SLOTS);
            if(o.drain.state==D_OPEN)
                assert(o.freshness.state==P3_PROVEN);
            if(o.freshness.state==P3_QUARANTINED)
                assert(o.drain.state!=D_OPEN);
            if(o.drain.state==D_BLOCKED)
                assert(o.freshness.state==P3_QUARANTINED);
            ++steps;
        }
    }
    printf("P4_COORDINATOR_RANDOMIZED_PASS transitions=%lu\n",steps);
}
int main(void)
{
    expiry_and_reconnect();
    stale_and_negative_events();
    fail_stop();
    bounded_and_limits();
    silent_loss_limit();
    randomized();
    puts("P4_COORDINATOR_ORACLE_PASS host-only; no ESP-IDF/real sockets");
    return 0;
}
