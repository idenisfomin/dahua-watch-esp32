/* Reviewer-style transition enumeration, independent from the first
 * test file. All true flags are model assumptions, not trusted SDK data. */
#include "../coordinator.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>

static unsigned long checked;
static void explore(p4_coord state, p3_ticket probe, d_ticket last,
                    d_ticket stale, uint64_t now, unsigned depth)
{
    if (!depth) return;
    for(unsigned op=0;op<11;++op) {
        p4_coord o=state;
        p3_ticket p=probe;
        d_ticket t=last,old=stale;
        const uint64_t at=now+(op==10 ? UINT64_C(15020) : 1);
        const d_state previous=state.drain.state;
        const p3_state previous_proof=state.freshness.state;
        switch(op) {
        case 0:(void)p4_begin(&o,at);break;
        case 1:p4_hint(&o,P3_HINT_GOT_IP,at);break;
        case 2:(void)p4_probe_start(&o,true,true,at,&p);break;
        case 3:(void)p4_probe_result(&o,p,true,true,at);break;
        case 4:old=t;(void)p4_admit(&o,true,true,at,&t);break;
        case 5:p4_hint(&o,P3_HINT_DISCONNECTED,at);break;
        case 6:p4_complete(&o,t,true,at);break;
        case 7:p4_complete(&o,old,true,at);break;
        case 8:{d_ticket cancelled;(void)p4_cancel_next(&o,at,&cancelled);}break;
        case 9:(void)p4_admit(&o,true,false,at,&t);break;
        case 10:p4_tick(&o,at);break;
        }
        unsigned active=0;
        for(unsigned i=0;i<P2_SLOTS;++i)active+=o.drain.slots[i].live;
        assert(o.drain.active==active&&active<=P2_SLOTS);
        assert(o.initialized);
        assert(o.freshness.initialized&&o.drain.initialized);
        if(o.drain.state==D_OPEN) {
            assert(o.freshness.state==P3_PROVEN);
            assert(o.freshness.due_ms>at);
        }
        if(o.drain.state==D_DRAINED)assert(active==0);
        if(o.freshness.state==P3_QUARANTINED)
            assert(o.drain.state!=D_OPEN);
        if(o.drain.state==D_BLOCKED)
            assert(o.freshness.state==P3_QUARANTINED);
        if(previous==D_BLOCKED)assert(o.drain.state==D_BLOCKED);
        if(previous_proof==P3_QUARANTINED)
            assert(o.freshness.state==P3_QUARANTINED);
        if(op==1 && previous!=D_OPEN)
            assert(o.drain.state!=D_OPEN);
        ++checked;
        explore(o,p,t,old,at,depth-1);
    }
}
int main(void)
{
    p4_coord o={0};
    p4_init(&o,0);
    p3_ticket p={0};
    d_ticket dt={0};
    explore(o,p,dt,dt,0,5);
    printf("P4_INDEPENDENT_ENUM_PASS transitions=%lu depth=5 choices=11\n",checked);
    return 0;
}
