#include "../owner.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static p5_owner new_owner(void)
{
    p5_owner o={0};
    p5_init(&o,0);
    assert(p5_status(&o)==P5_IDLE);
    return o;
}
static void first_connect(p5_owner *o)
{
    assert(p5_request(o,0));
    assert(p5_poll(o,999).kind==P5_NONE);
    assert(p5_poll(o,1000).kind==P5_CONNECT_INTENT);
    assert(p5_poll(o,1001).kind==P5_NONE);
    assert(p5_status(o)==P5_CONNECT_OUTSTANDING);
    p5_connect_ack(o,true,1002);
    assert(p5_status(o)==P5_CONNECTING);
}
static void test_first_and_proof(void)
{
    p5_owner o=new_owner();
    p5_hint(&o,P3_HINT_GOT_IP,0);
    assert(o.model.drain.state==D_CLOSED);
    first_connect(&o);
    p5_hint(&o,P3_HINT_GOT_IP,1003);
    assert(o.model.drain.state==D_CLOSED);
    p3_ticket t={0};
    assert(!p5_probe_start(&o,true,false,1004,&t));
    assert(p5_probe_start(&o,true,true,1005,&t));
    assert(!p5_probe_result(&o,(p3_ticket){t.epoch+1,t.serial},true,true,1006));
    assert(p5_probe_result(&o,t,true,true,1007));
    assert(p5_status(&o)==P5_ACTIVE&&o.attempts==0);
    d_ticket a;
    assert(p5_admit(&o,true,true,1008,&a));
    p5_hint(&o,P3_HINT_DISCONNECTED,1009);
    assert(p5_status(&o)==P5_DRAIN);
    assert(p5_poll(&o,1010).kind==P5_CANCEL_INTENT);
    assert(p5_poll(&o,1011).kind==P5_NONE);
    p5_complete(&o,a,true,1012);
    assert(o.model.drain.state==D_DRAINED);
    assert(p5_poll(&o,2008).kind==P5_NONE);
    assert(p5_poll(&o,2009).kind==P5_CONNECT_INTENT);
    /* A late event is never sufficient to validate this new attempt. */
    p5_hint(&o,P3_HINT_GOT_IP,2010);
    assert(o.model.drain.state!=D_OPEN);
}
static void test_backoff(void)
{
    p5_owner o=new_owner();
    assert(p5_request(&o,0));
    uint64_t when=1000;
    const uint64_t next[]={2000,4000,8000,16000,32000,60000,60000};
    for(unsigned i=0;i<7;++i) {
        assert(p5_poll(&o,when).kind==P5_CONNECT_INTENT);
        p5_connect_ack(&o,false,when+1);
        assert(p5_poll(&o,when+1+next[i]-1).kind==P5_NONE);
        when+=1+next[i];
    }
    assert(p5_poll(&o,when).kind==P5_CONNECT_INTENT);
}
static void test_missing_ack(void)
{
    p5_owner o=new_owner();assert(p5_request(&o,0));
    assert(p5_poll(&o,1000).kind==P5_CONNECT_INTENT);
    assert(p5_poll(&o,2999).kind==P5_NONE);
    assert(p5_poll(&o,3000).kind==P5_FAULT_INTENT);
    p5_connect_ack(&o,true,3001);
    assert(p5_poll(&o,100000).kind==P5_FAULT_INTENT);
    assert(p5_status(&o)==P5_FAULT);
}
static void test_sticky(void)
{
    p5_owner o=new_owner();
    assert(p5_request(&o,0));
    p5_hint(&o,P3_HINT_QUEUE_FAULT,1);
    assert(p5_poll(&o,1000).kind==P5_FAULT_INTENT);
    assert(!p5_request(&o,1001));
    p5_init(&o,1002);
    assert(p5_status(&o)==P5_FAULT);
    o=new_owner();assert(p5_request(&o,0));
    assert(p5_poll(&o,1000).kind==P5_CONNECT_INTENT);
    p5_connect_ack(&o,true,1001);
    p3_ticket p={0};
    assert(p5_probe_start(&o,true,true,1002,&p));
    assert(p5_probe_result(&o,p,true,true,1003));
    d_ticket dt={0};
    assert(p5_admit(&o,true,true,1004,&dt));
    p5_hint(&o,P3_HINT_DISCONNECTED,1005);
    p5_complete(&o,dt,false,1006);
    assert(p5_status(&o)==P5_FAULT);
    o=new_owner();assert(p5_request(&o,0));
    p5_hint(&o,P3_HINT_STOPPED,1);
    assert(p5_poll(&o,1000).kind==P5_FAULT_INTENT);
    assert(p5_status(&o)==P5_FAULT);

    o=(p5_owner){0};p5_init(&o,UINT64_MAX-500);
    assert(!p5_request(&o,UINT64_MAX-500));
    assert(p5_status(&o)==P5_FAULT);

    o=new_owner();assert(p5_request(&o,0));
    assert(p5_poll(&o,1000).kind==P5_CONNECT_INTENT);
    p5_connect_ack(&o,true,1001);
    p5_poll(&o,30000);
    p5_poll(&o,29999);
    assert(p5_status(&o)==P5_FAULT);
}
static void test_stress(void)
{
    uint32_t r=UINT32_C(0x6b39b14d);
    unsigned long transitions=0;
    for(unsigned run=0;run<1000;++run) {
        p5_owner o=new_owner();
        assert(p5_request(&o,0));
        uint64_t now=0;
        for(unsigned cycle=0;cycle<30;++cycle) {
            /* Advance to scheduled time; owners may be woken late. */
            now=o.retry_due;
            if (now<=o.last_ms) now=o.last_ms+1;
            p5_action a=p5_poll(&o,now);
            assert(a.kind==P5_CONNECT_INTENT);
            r^=r<<13;r^=r>>17;r^=r<<5;
            bool accepted=(r&7U)!=0;
            p5_connect_ack(&o,accepted,++now);
            if(accepted) {
                p3_ticket pt={0};
                assert(p5_probe_start(&o,true,true,++now,&pt));
                bool verified=(r&15U)!=0;
                assert(p5_probe_result(&o,pt,verified,verified,++now)==verified);
                if(verified) {
                    d_ticket work;
                    assert(p5_admit(&o,true,true,++now,&work));
                    p5_hint(&o,P3_HINT_DISCONNECTED,++now);
                    assert(p5_poll(&o,++now).kind==P5_CANCEL_INTENT);
                    p5_complete(&o,work,true,++now);
                }
            }
            assert(p5_status(&o)==P5_WAIT_RETRY);
            assert(o.model.drain.active==0);
            assert(o.model.drain.state==D_DRAINED ||
                   o.model.drain.state==D_CLOSED);
            assert(p5_poll(&o,now).kind==P5_NONE);
            ++transitions;
        }
    }
    printf("P5_HOST_STRESS_PASS complete_recovery_cycles=%lu\n",transitions);
}
int main(void)
{
    test_first_and_proof();
    test_backoff();
    test_missing_ack();
    test_sticky();
    test_stress();
    puts("P5_OWNER_ORACLE_PASS model CONNECT/CANCEL intents only");
}
