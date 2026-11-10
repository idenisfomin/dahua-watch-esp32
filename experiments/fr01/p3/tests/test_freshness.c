#include "../freshness.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static p3_owner fresh(void)
{
    p3_owner o={0};
    p3_init(&o,0);
    assert(o.initialized && o.state==P3_OFFLINE);
    return o;
}
static void scenario_basics(void)
{
    p3_owner o=fresh(); p3_ticket t={0};
    p3_hint(&o,P3_HINT_GOT_IP,1);
    p3_hint(&o,P3_HINT_CONNECTED,2);
    assert(o.state==P3_OFFLINE && !p3_lease_current(&o,2));
    assert(p3_begin_attempt(&o,3));
    p3_hint(&o,P3_HINT_GOT_IP,4);
    assert(o.state==P3_CONNECTING);
    assert(!p3_probe_start(&o,true,false,5,&t));
    assert(!p3_probe_start(&o,false,true,6,&t));
    assert(!p3_lease_current(&o,7));
    assert(p3_probe_start(&o,true,true,8,&t));
    assert(!p3_probe_start(&o,true,true,9,&t));
    assert(!p3_probe_result(&o,(p3_ticket){t.epoch,t.serial+1},true,true,10));
    assert(!p3_probe_result(&o,t,true,false,11));
    assert(o.state==P3_OFFLINE);
    assert(p3_begin_attempt(&o,12));
    p3_ticket t2;
    assert(p3_probe_start(&o,true,true,13,&t2));
    assert(!p3_probe_result(&o,t,true,true,14));
    assert(p3_probe_result(&o,t2,true,true,15));
    assert(o.state==P3_PROVEN && p3_lease_current(&o,15));
    p3_hint(&o,P3_HINT_GOT_IP,16);
    assert(p3_lease_current(&o,17));
    assert(!p3_lease_current(&o,15015));
    assert(o.state==P3_OFFLINE);
}
static void scenario_loss_stale(void)
{
    p3_owner o=fresh(); p3_ticket old,current;
    assert(p3_begin_attempt(&o,0));
    assert(p3_probe_start(&o,true,true,1,&old));
    p3_hint(&o,P3_HINT_DISCONNECTED,2);
    p3_hint(&o,P3_HINT_GOT_IP,3);
    assert(!p3_probe_result(&o,old,true,true,4));
    assert(o.state==P3_OFFLINE);
    assert(p3_begin_attempt(&o,5));
    assert(p3_probe_start(&o,true,true,6,&current));
    assert(current.epoch!=old.epoch);
    assert(!p3_probe_result(&o,old,true,true,7));
    assert(p3_probe_result(&o,current,true,true,8));
    p3_hint(&o,P3_HINT_LOST_IP,9);
    assert(o.state==P3_OFFLINE);
    assert(!p3_probe_result(&o,current,true,true,10));
    p3_hint(&o,P3_HINT_CONNECTED,11);
    assert(!p3_lease_current(&o,11));
}
static void scenario_fail_closed(void)
{
    p3_owner o=fresh();p3_ticket t;
    assert(p3_begin_attempt(&o,0));
    assert(p3_probe_start(&o,true,true,1,&t));
    assert(!p3_probe_result(&o,t,true,true,10001));
    assert(o.state==P3_OFFLINE);
    assert(p3_begin_attempt(&o,10002));
    p3_hint(&o,P3_HINT_QUEUE_FAULT,10003);
    assert(o.state==P3_QUARANTINED);
    assert(!p3_begin_attempt(&o,10004));
    p3_init(&o,10005);
    assert(o.state==P3_QUARANTINED);
    o=fresh(); assert(p3_begin_attempt(&o,0));
    p3_tick(&o,30000);
    assert(o.state==P3_OFFLINE);
    assert(p3_begin_attempt(&o,30001));
    p3_tick(&o,30000);
    assert(o.state==P3_QUARANTINED);
    o=fresh();o.epoch=UINT64_MAX;
    assert(!p3_begin_attempt(&o,0) && o.state==P3_QUARANTINED);
    o=fresh();o.serial=UINT64_MAX;
    assert(p3_begin_attempt(&o,0));
    assert(!p3_probe_start(&o,true,true,0,&t));
    assert(o.state==P3_QUARANTINED);
    o=fresh();p3_tick(&o,UINT64_MAX-1);
    assert(!p3_begin_attempt(&o,UINT64_MAX));
    assert(o.state==P3_QUARANTINED);
    o=fresh();assert(p3_begin_attempt(&o,0));
    p3_hint(&o,(p3_hint_kind)99,1);
    assert(o.state==P3_QUARANTINED);
}
/* Adversarial limitation: physical loss cannot be inferred from a
 * missing event. A previously attested, unexpired model lease remains
 * true, which MUST NOT be treated as a guarantee of physical link. */
static void scenario_silent_physical_loss_limit(void)
{
    p3_owner o=fresh();p3_ticket t;
    assert(p3_begin_attempt(&o,0));
    assert(p3_probe_start(&o,true,true,1,&t));
    assert(p3_probe_result(&o,t,true,true,2));
    /* AP is hypothetically lost at t=3. No event reaches the owner. */
    assert(p3_lease_current(&o,4));
    assert(!p3_lease_current(&o,15002));
    puts("P3_SILENT_LOSS_LIMIT_CONFIRMED: lease alone cannot detect silent loss");
}
static void scenario_stress(void)
{
    unsigned long transitions=0;
    uint32_t rng=UINT32_C(0x8b9ddaf7);
    for (unsigned run=0;run<2000;++run) {
        p3_owner o=fresh();p3_ticket ticket={0,0},stale={0,0};
        uint64_t now=0;
        for(unsigned j=0;j<150;++j) {
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            now+=1+(rng&15U);
            int op=(int)(rng%11);
            p3_state before=o.state;
            switch(op) {
            case 0: (void)p3_begin_attempt(&o,now);break;
            case 1: p3_hint(&o,P3_HINT_GOT_IP,now);break;
            case 2: p3_hint(&o,P3_HINT_CONNECTED,now);break;
            case 3: p3_hint(&o,P3_HINT_DISCONNECTED,now);break;
            case 4: p3_hint(&o,P3_HINT_LOST_IP,now);break;
            case 5: stale=ticket;(void)p3_probe_start(&o,true,true,now,&ticket);break;
            case 6: (void)p3_probe_result(&o,ticket,true,true,now);break;
            case 7: (void)p3_probe_result(&o,stale,true,true,now);break;
            case 8: (void)p3_probe_result(&o,ticket,false,true,now);break;
            case 9: (void)p3_lease_current(&o,now);break;
            case 10: p3_tick(&o,now);break;
            }
            assert(o.initialized && o.state<=P3_QUARANTINED);
            if (before==P3_QUARANTINED) assert(o.state==P3_QUARANTINED);
            if (op==1||op==2) assert(o.state!=P3_PROVEN || before==P3_PROVEN);
            if (op==3||op==4) assert(o.state!=P3_PROVEN);
            ++transitions;
        }
    }
    printf("P3_HOST_STRESS_PASS transitions=%lu no physical networking\n",transitions);
}
int main(void)
{
    scenario_basics();
    scenario_loss_stale();
    scenario_fail_closed();
    scenario_silent_physical_loss_limit();
    scenario_stress();
    puts("P3_FRESHNESS_ORACLE_PASS: model only; no SDK, TLS or transport gate");
    return 0;
}
