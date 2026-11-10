#include "../lifecycle.h"
#include <assert.h>
#include <stdio.h>

static void fresh(p6_runtime *s)
{
    assert(p6_init(s,0));
    assert(p6_step(s,0).kind==P5_NONE);
}
static void prepared(p6_runtime *s, d_ticket *t)
{
    assert(p5_request(&s->bridge.owner,0));
    for(uint64_t time=100;time<1000;time+=100)
        assert(p6_step(s,time).kind==P5_NONE);
    assert(p6_step(s,1000).kind==P5_CONNECT_INTENT);
    p5_connect_ack(&s->bridge.owner,true,1000);
    p3_ticket probe={0};
    assert(p5_probe_start(&s->bridge.owner,true,true,1000,&probe));
    assert(p5_probe_result(&s->bridge.owner,probe,true,true,1000));
    assert(p6_mock_admit(s,true,true,1000,t));
    assert(s->active==1 && s->resources[t->slot].live);
}
static void test_periodicity(void)
{
    p6_runtime s={0};fresh(&s);
    assert(p6_step(&s,100).kind==P5_NONE);
    assert(p6_step(&s,200).kind==P5_NONE);
    assert(p6_step(&s,450).kind==P5_NONE);
    assert(p6_step(&s,701).kind==P5_FAULT_INTENT);
    assert(p6_step(&s,702).kind==P5_FAULT_INTENT);
    assert(!p6_mock_admit(&s,true,true,703,NULL));
    p6_runtime bad={0};fresh(&bad);
    assert(p6_step(&bad,100).kind==P5_NONE);
    assert(p6_step(&bad,99).kind==P5_FAULT_INTENT);
    assert(!p6_init(&bad,101));
    puts("P6_PERIODICITY_PASS 250 accepted / 251 rejected");
}
static void test_cancellation_not_release(void)
{
    p6_runtime s={0};fresh(&s);
    d_ticket a={0};prepared(&s,&a);
    p5_hint(&s.bridge.owner,P3_HINT_DISCONNECTED,1001);
    assert(p6_step(&s,1002).kind==P5_CANCEL_INTENT);
    assert(s.active==1 && s.resources[a.slot].live);
    assert(s.resources[a.slot].cancel_sent);
    assert(p6_step(&s,1003).kind==P5_NONE);
    assert(!p6_mock_retire(&s,(d_ticket){a.epoch,a.serial+1,a.slot},true,1004));
    assert(s.active==1);
    assert(p6_mock_retire(&s,a,true,1005));
    assert(!p6_mock_retire(&s,a,true,1006));
    assert(s.active==0);
    assert(s.bridge.owner.model.drain.state==D_DRAINED);
    puts("P6_EXACT_TICKET_RETIRE_PASS");
}
static void test_failed_cleanup(void)
{
    p6_runtime s={0};fresh(&s);
    d_ticket a={0};prepared(&s,&a);
    p5_hint(&s.bridge.owner,P3_HINT_DISCONNECTED,1001);
    assert(p6_step(&s,1002).kind==P5_CANCEL_INTENT);
    assert(!p6_mock_retire(&s,a,false,1003));
    assert(s.active==1);
    assert(s.bridge.owner.model.drain.state==D_BLOCKED);
    assert(p6_step(&s,1100).kind==P5_FAULT_INTENT);
    assert(!p6_mock_admit(&s,true,true,1100,&a));
    puts("P6_FAILED_CLEANUP_STICKY_PASS");
}
static void test_unconfirmed_timeout(void)
{
    p6_runtime s={0};fresh(&s);
    d_ticket a={0};prepared(&s,&a);
    p5_hint(&s.bridge.owner,P3_HINT_DISCONNECTED,1001);
    assert(p6_step(&s,1002).kind==P5_CANCEL_INTENT);
    for(uint64_t n=1100;n<6100;n+=100)
        (void)p6_step(&s,n);
    assert(p6_step(&s,6101).kind==P5_FAULT_INTENT);
    assert(s.bridge.owner.model.drain.state==D_BLOCKED);
    assert(!p6_mock_retire(&s,a,true,6102));
    puts("P6_MISSING_COMPLETION_BLOCKED_PASS");
}
static void test_positive_events(void)
{
    p6_runtime s={0};fresh(&s);
    assert(p5_rtos_post(&s.bridge,P3_HINT_GOT_IP));
    assert(p5_rtos_post(&s.bridge,P3_HINT_CONNECTED));
    assert(p6_step(&s,100).kind==P5_NONE);
    assert(s.bridge.owner.model.drain.state==D_CLOSED);
    for(unsigned i=0;i<P5_EVENTS_CAP;++i)
        assert(p5_rtos_post(&s.bridge,P3_HINT_GOT_IP));
    assert(!p5_rtos_post(&s.bridge,P3_HINT_GOT_IP));
    assert(p6_step(&s,200).kind==P5_FAULT_INTENT);
    assert(!p6_mock_admit(&s,true,true,200,NULL));
    p6_runtime another={0};fresh(&another);
    d_ticket dummy={0};
    for(unsigned i=0;i<P5_EVENTS_CAP;++i)
        assert(p5_rtos_post(&another.bridge,P3_HINT_GOT_IP));
    assert(!p5_rtos_post(&another.bridge,P3_HINT_GOT_IP));
    assert(!p6_mock_admit(&another,true,true,0,&dummy));
    assert(another.terminal);
    puts("P6_QUEUE_OVERFLOW_FAULT_PASS");
}
int main(void)
{
    /* No copying an initialized queue or its pthread mutex. */
    test_periodicity();
    test_cancellation_not_release();
    test_failed_cleanup();
    test_unconfirmed_timeout();
    test_positive_events();
    puts("P6_LIFECYCLE_ORACLE_PASS host-only, no real I/O");
    return 0;
}
