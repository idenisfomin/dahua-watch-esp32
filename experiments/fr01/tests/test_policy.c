#include "../recovery_policy.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned assertions_scenarios;
static fr01_policy ready(unsigned consumed)
{
    fr01_policy p = {0};
    assert(fr01_policy_init(&p, (fr01_ledger){true,consumed}, 0, 0) == FR01_PERSIST);
    assert(p.reserved == consumed+1);
    assert(fr01_policy_step(&p, FR01_TICK, 0) == FR01_NONE);
    assert(fr01_policy_step(&p, FR01_PERSIST_OK, 1) == FR01_NONE);
    uint64_t due = p.due_ms;
    assert(fr01_policy_step(&p, FR01_TICK, due-1) == FR01_NONE);
    assert(fr01_policy_step(&p, FR01_TICK, due) == FR01_CONNECT);
    assert(fr01_policy_step(&p, FR01_TICK, due) == FR01_NONE);
    assert(fr01_policy_step(&p, FR01_CONNECT_OK, due) == FR01_NONE);
    return p;
}
static void sealed(fr01_policy *p, uint64_t now)
{
    fr01_event late[] = {FR01_CONNECTED,FR01_GOT_IP,FR01_MARKER_ACK,
                        FR01_PERSIST_OK,FR01_CONNECT_OK};
    for (unsigned i=0;i<sizeof(late)/sizeof(late[0]);++i) {
        assert(fr01_policy_step(p,late[i],now)==FR01_NONE);
        assert(!p->link_seen&&!p->ip_seen);
        assert(p->state==FR01_SAFE_OFFLINE||p->state==FR01_RECOVERING||
               p->state==FR01_REBOOT_REQUESTED);
    }
}
int main(void)
{
    const unsigned bases[]={5000,10000,20000,40000,80000,160000};
    /* Boundary values for every allowed slot and bounded jitter. */
    for(unsigned n=0;n<6;++n){
        for(unsigned j=0;j<=bases[n]/4;++j){
            fr01_policy p={0};
            assert(fr01_policy_init(&p,(fr01_ledger){true,n},0,j)==FR01_PERSIST);
            assert(p.delay_ms==bases[n]+j&&p.delay_ms<=300000);
        }
        fr01_policy p=ready(n);
        assert(p.reserved==n+1);
        fr01_policy_step(&p,FR01_NO_AP,p.last_ms);
        assert(p.state==(n==5?FR01_SAFE_OFFLINE:FR01_RECOVERING));
        fr01_action a=fr01_policy_step(&p,FR01_DRAIN_OK,p.last_ms);
        assert(a==(n==5?FR01_NONE:FR01_REBOOT));
        assert(fr01_policy_step(&p,FR01_DRAIN_OK,p.last_ms)==FR01_NONE);
        sealed(&p,p.last_ms);
    }
    ++assertions_scenarios;
    /* No automatic rearm for corrupt/missing/exhausted ledger. */
    fr01_ledger bad[]={{false,0},{false,3},{true,6},{true,UINT32_MAX}};
    for(unsigned n=0;n<4;++n){fr01_policy p={0};
        assert(fr01_policy_init(&p,bad[n],0,0)==FR01_NONE);
        assert(p.state==FR01_SAFE_OFFLINE);sealed(&p,0);
        assert(fr01_policy_init(&p,(fr01_ledger){true,0},0,0)==FR01_NONE);
    }
    ++assertions_scenarios;
    /* Durable ACK: before, at deadline; write failure; crash consumes slot. */
    for(unsigned n=0;n<3;++n){fr01_policy p={0};
        assert(fr01_policy_init(&p,(fr01_ledger){true,0},0,0)==FR01_PERSIST);
        fr01_policy_step(&p,n==2?FR01_PERSIST_ERROR:FR01_PERSIST_OK,n==0?1999:2000);
        assert(p.state==(n==0?FR01_RETRY_WAIT:FR01_SAFE_OFFLINE));
    }
    for(unsigned n=0;n<6;++n){fr01_policy p={0};
        assert(fr01_policy_init(&p,(fr01_ledger){true,n},0,0)==FR01_PERSIST);
        /* Simulated crash after commit but before ACK: no connect issued. */
        fr01_policy fresh={0};
        fr01_action a=fr01_policy_init(&fresh,(fr01_ledger){true,p.reserved},0,0);
        assert(a==(n==5?FR01_NONE:FR01_PERSIST));
    }
    ++assertions_scenarios;
    fr01_event faults[]={FR01_CONNECT_ERROR,FR01_DRAIN_ERROR,FR01_AUTH_FAILURE,
                         FR01_STOP,FR01_CRITICAL_ERROR};
    for(unsigned n=0;n<5;++n){fr01_policy p=ready(0);
        fr01_policy_step(&p,FR01_CONNECTED,p.last_ms);
        fr01_policy_step(&p,FR01_GOT_IP,p.last_ms);
        assert(p.state==FR01_IP_UNVERIFIED&&p.link_seen&&p.ip_seen);
        fr01_policy_step(&p,faults[n],p.last_ms);assert(p.state==FR01_SAFE_OFFLINE);
        sealed(&p,p.last_ms);
    }
    ++assertions_scenarios;
    /* No DHCP / even an observed IP is not validated: bounded 30s wait. */
    for(unsigned n=0;n<2;++n){fr01_policy p=ready(0);uint64_t due=p.due_ms;
        if(n)fr01_policy_step(&p,FR01_GOT_IP,p.last_ms);
        fr01_policy_step(&p,FR01_TICK,due-1);assert(p.state!=FR01_RECOVERING);
        fr01_policy_step(&p,FR01_GOT_IP,due);assert(p.state==FR01_RECOVERING);
        uint64_t drain=p.due_ms;sealed(&p,due);
        fr01_policy_step(&p,FR01_DISCONNECTED,due+1);assert(p.due_ms==drain);
        fr01_policy_step(&p,FR01_DRAIN_OK,drain);assert(p.state==FR01_SAFE_OFFLINE);
    }
    ++assertions_scenarios;
    /* Every ordering of CONNECTED, GOT, loss, duplicates after loss. */
    fr01_event orders[6][3]={{FR01_CONNECTED,FR01_GOT_IP,FR01_DISCONNECTED},
        {FR01_CONNECTED,FR01_DISCONNECTED,FR01_GOT_IP},
        {FR01_GOT_IP,FR01_CONNECTED,FR01_DISCONNECTED},
        {FR01_GOT_IP,FR01_DISCONNECTED,FR01_CONNECTED},
        {FR01_DISCONNECTED,FR01_CONNECTED,FR01_GOT_IP},
        {FR01_DISCONNECTED,FR01_GOT_IP,FR01_CONNECTED}};
    for(unsigned round=0;round<20000;++round){fr01_policy p=ready(0);
        for(unsigned i=0;i<3;++i)fr01_policy_step(&p,orders[round%6][i],p.last_ms);
        assert(p.state==FR01_RECOVERING);sealed(&p,p.last_ms);
        fr01_policy_step(&p,FR01_LOST_IP,p.last_ms);
        assert(p.state==FR01_RECOVERING&&p.reserved==1);
    }
    ++assertions_scenarios;
    fr01_policy p=ready(0);
    fr01_policy_step(&p,FR01_CONNECTED,p.last_ms);
    fr01_policy_step(&p,FR01_CONNECTED,p.last_ms);
    fr01_policy_step(&p,FR01_GOT_IP,p.last_ms);
    fr01_policy_step(&p,FR01_GOT_IP,p.last_ms);
    assert(p.state==FR01_IP_UNVERIFIED&&p.link_seen&&p.ip_seen&&p.reserved==1);
    fr01_policy_step(&p,FR01_LOST_IP,p.last_ms);sealed(&p,p.last_ms);
    ++assertions_scenarios;
    p=ready(0);fr01_policy_step(&p,FR01_TICK,p.last_ms-1);assert(p.state==FR01_SAFE_OFFLINE);
    p=(fr01_policy){0};assert(fr01_policy_init(&p,(fr01_ledger){true,0},UINT64_MAX,0)==FR01_NONE);
    p=(fr01_policy){0};fr01_policy_init(&p,(fr01_ledger){true,0},UINT64_MAX-2001,0);
    fr01_policy_step(&p,FR01_PERSIST_OK,UINT64_MAX-2000);assert(p.state==FR01_SAFE_OFFLINE);
    p=ready(0);fr01_policy_step(&p,(fr01_event)999,p.last_ms);assert(p.state==FR01_SAFE_OFFLINE);
    p=ready(0);assert(fr01_policy_init(&p,(fr01_ledger){true,0},0,0)==FR01_NONE);
    assert(p.state==FR01_SAFE_OFFLINE);
    ++assertions_scenarios;
    /* Crash before commit does not spend a slot or issue CONNECT; after ACK
       the next boot must use committed consumed, even if CONNECT never ran. */
    for(unsigned committed=0;committed<2;++committed){
        fr01_policy before={0},after={0};
        assert(fr01_policy_init(&before,(fr01_ledger){true,0},0,0)==FR01_PERSIST);
        if(committed)fr01_policy_step(&before,FR01_PERSIST_OK,1);
        assert(fr01_policy_init(&after,(fr01_ledger){true,committed},0,0)==FR01_PERSIST);
        assert(after.reserved==committed+1);
    }
    p=(fr01_policy){0};fr01_policy_step(&p,FR01_TICK,0);
    assert(fr01_policy_init(&p,(fr01_ledger){true,0},0,0)==FR01_NONE);
    ++assertions_scenarios;
    printf("FR01_POLICY_PASS groups=%u permutations=6 stress_boots=20000 sizeof_policy=%zu; no SDK reset/network validation claimed\n",assertions_scenarios,sizeof(p));
}
