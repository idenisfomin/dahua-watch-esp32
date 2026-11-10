#include "../owner_queue.h"

#include <pthread.h>
#include <limits.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
 fprintf(stderr, "FAILED %s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); \
} } while(0)

typedef struct {
    np04_proof join_result;
    np04_proof quiet_result;
    unsigned joined_calls;
    unsigned quiet_calls;
    char order[128];
    unsigned used;
    np04_bus *reenter;
    np04_bus *fault_during_probe;
    tp_ticket expected[TP_MAX_OPS];
    unsigned expected_count;
    unsigned seen;
} fake_witness;

static void record(fake_witness *w, char type, tp_ticket t) {
    if (w->expected_count != 0) {
        const tp_ticket want = w->expected[w->seen % w->expected_count];
        CHECK(t.epoch == want.epoch && t.serial == want.serial &&
              t.owner_id == want.owner_id);
        ++w->seen;
    }
    if (w->used + 1 < sizeof(w->order)) {
        w->order[w->used++] = type;
        w->order[w->used] = '\0';
    }
}
static np04_proof joined(void *ctx,tp_ticket t) {
    fake_witness *w=ctx;
    ++w->joined_calls; record(w,'J',t);
    if (w->reenter != NULL)
        CHECK(np04_owner_step(w->reenter) == NP04_QUARANTINED);
    if (w->fault_during_probe != NULL)
        CHECK(np04_signal_fault(w->fault_during_probe) == NP04_OK);
    return w->join_result;
}
static np04_proof quiesced(void *ctx,tp_ticket t) {
    fake_witness *w=ctx;
    ++w->quiet_calls; record(w,'Q',t);
    return w->quiet_result;
}
typedef struct {
    tp_owner owner;
    np02_gate gate;
    np03_executor executor;
    np04_bus bus;
    fake_witness witness;
} fixture;
static void setup(fixture *f) {
    *f=(fixture){0};
    CHECK(tp_init(&f->owner)==TP_OK);
    CHECK(np02_init(&f->gate,&f->owner)==NP02_OK);
    CHECK(np03_init(&f->executor,&f->gate)==NP03_OK);
    np04_witness w={joined,quiesced,&f->witness};
    CHECK(np04_init(&f->bus,&f->executor,w)==NP04_OK);
    CHECK(tp_activate(&f->owner,true)==TP_OK);
}
static tp_ticket start(fixture *f,unsigned owner_id) {
    tp_ticket t={0};
    CHECK(np04_owner_start(&f->bus,owner_id,true,&t)==NP04_OK);
    CHECK(t.owner_id==owner_id && t.epoch==f->owner.epoch);
    return t;
}
typedef struct {
    unsigned inits,performs,classifies,closes,cleanups;
    int object;
    np04_bus *inject_wifi;
} fake_http;
static void *http_init(void *ctx) {
    fake_http *h=ctx; ++h->inits; return &h->object;
}
static int http_perform(void *ctx,void *handle) {
    fake_http *h=ctx; CHECK(handle==&h->object);
    ++h->performs;
    if (h->inject_wifi != NULL)
        CHECK(np04_signal_wifi_lost(h->inject_wifi) == NP04_OK);
    return 0;
}
static tp_outcome http_classify(void *ctx,void *handle) {
    fake_http *h=ctx; CHECK(handle==&h->object);
    ++h->classifies; return TP_KNOWN_SUCCESS;
}
static int http_close(void *ctx,void *handle) {
    fake_http *h=ctx; CHECK(handle==&h->object);
    ++h->closes; return 0;
}
static int http_cleanup(void *ctx,void *handle) {
    fake_http *h=ctx; CHECK(handle==&h->object);
    ++h->cleanups; return 0;
}
static const np03_http_backend backend={
    http_init,http_perform,http_classify,http_close,http_cleanup
};
static fake_http run(fixture *f,tp_ticket t) {
    fake_http h={0};
    CHECK(np04_owner_run(&f->bus,t,&backend,&h)==NP04_WAIT);
    CHECK(h.inits==1 && h.performs==1 && h.classifies==1 &&
          h.closes==1 && h.cleanups==1);
    return h;
}
static np04_event ev(np04_event_kind kind,tp_ticket t) {
    return (np04_event){kind,t};
}
static void post(fixture *f,np04_event_kind kind,tp_ticket t) {
    CHECK(np04_post(&f->bus,ev(kind,t))==NP04_OK);
}
static void prove(fixture *f,tp_ticket t) {
    post(f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f->bus)==NP04_OK);
    post(f,NP04_QUIESCED,t);
    CHECK(np04_owner_step(&f->bus)==NP04_OK);
}
static void quarantined(fixture *f) {
    CHECK(f->owner.state==TP_QUARANTINED);
    CHECK(tp_activate(&f->owner,true)==TP_QUARANTINED_RESULT);
}

static void q01(void) {
    tp_owner o={0}; np02_gate g={0}; np03_executor x={0}; np04_bus b={0};
    fake_witness w={0};
    CHECK(tp_init(&o)==TP_OK);
    CHECK(np02_init(&g,&o)==NP02_OK);
    CHECK(np03_init(&x,&g)==NP03_OK);
    CHECK(np04_init(&b,&x,(np04_witness){joined,quiesced,&w})==NP04_OK);
    CHECK(atomic_load(&b.read)==0 && atomic_load(&b.write)==0);
    CHECK(np04_owner_step(&b)==NP04_EMPTY);
}
static void q02(void) {
    np04_bus b={0}; np03_executor ex={0};
    CHECK(np04_init(NULL,&ex,(np04_witness){0})==NP04_INVALID);
    CHECK(np04_init(&b,NULL,(np04_witness){0})==NP04_INVALID);
    CHECK(np04_init(&b,&ex,(np04_witness){0})==NP04_INVALID);
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    CHECK(np04_init(&f.bus,&f.executor,
          (np04_witness){joined,quiesced,&f.witness})==NP04_BLOCKED);
    CHECK(tp_can_send(&f.owner,t));
}
static void q03(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    CHECK(f.gate.active_count==1 && f.owner.active_count==1);
    CHECK(f.executor.slots[0].phase==NP03_SLOT_BOUND);
    CHECK(atomic_load(&f.bus.write)==0);
    CHECK(tp_can_send(&f.owner,t));
}
static void q04(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_JOINED,t); post(&f,NP04_QUIESCED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    CHECK(np04_owner_step(&f.bus)==NP04_EMPTY);
    CHECK(strcmp(f.witness.order,"JQ")==0);
    CHECK(f.owner.active_count==1);
}
static void q05(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    prove(&f,t);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_PUBLISHED);
    CHECK(f.owner.active_count==0 && f.gate.active_count==0);
}
static void q06(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    CHECK(f.owner.active_count==1);
}
static void q07(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_QUIESCED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_BLOCKED);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    CHECK(f.owner.state==TP_ONLINE);
}
static void q08(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    f.witness.join_result=NP04_PROOF_PENDING;
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_WAIT);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    f.witness.join_result=NP04_PROOF_VERIFIED;
    prove(&f,t);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_PUBLISHED);
}
static void q09(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    f.witness.quiet_result=NP04_PROOF_PENDING;
    post(&f,NP04_QUIESCED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_WAIT);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    f.witness.quiet_result=NP04_PROOF_VERIFIED;
    post(&f,NP04_QUIESCED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_PUBLISHED);
}
static void q10(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    f.witness.join_result=NP04_PROOF_FAILED;
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    quarantined(&f);
}
static void q11(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    f.witness.quiet_result=NP04_PROOF_FAILED;
    post(&f,NP04_QUIESCED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    quarantined(&f);
}
static void q12(void) {
    fixture f; setup(&f); tp_ticket old=start(&f,1); (void)run(&f,old);
    prove(&f,old);
    CHECK(np04_owner_publish(&f.bus,old)==NP04_PUBLISHED);
    tp_ticket next=start(&f,2);
    const unsigned count=f.witness.joined_calls;
    post(&f,NP04_JOINED,old);
    CHECK(np04_owner_step(&f.bus)==NP04_STALE);
    CHECK(f.witness.joined_calls==count && tp_can_send(&f.owner,next));
}
static void q13(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    tp_ticket bad=t; ++bad.serial;
    post(&f,NP04_JOINED,bad); CHECK(np04_owner_step(&f.bus)==NP04_STALE);
    bad=t; ++bad.epoch;
    post(&f,NP04_JOINED,bad); CHECK(np04_owner_step(&f.bus)==NP04_STALE);
    bad=t; ++bad.owner_id;
    post(&f,NP04_JOINED,bad); CHECK(np04_owner_step(&f.bus)==NP04_STALE);
    CHECK(f.witness.joined_calls==0 && tp_can_send(&f.owner,t));
}
static void q14(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    post(&f,NP04_DEADLINE,t);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    quarantined(&f);
}
static void q15(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1),bad=t;
    ++bad.serial;
    post(&f,NP04_DEADLINE,bad);
    CHECK(np04_owner_step(&f.bus)==NP04_STALE);
    CHECK(tp_can_send(&f.owner,t));
}
static void q16(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    for(unsigned i=0;i<NP04_CAPACITY;i++) post(&f,NP04_JOINED,t);
    CHECK(np04_post(&f.bus,ev(NP04_JOINED,t))==NP04_FULL);
    CHECK((atomic_load(&f.bus.sticky)&NP04_FLAG_OVERFLOW)!=0);
    CHECK(atomic_load(&f.bus.write)-atomic_load(&f.bus.read)==NP04_CAPACITY);
}
static void q17(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    for(unsigned i=0;i<NP04_CAPACITY;i++) post(&f,NP04_JOINED,t);
    CHECK(np04_post(&f.bus,ev(NP04_JOINED,t))==NP04_FULL);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    CHECK(f.witness.joined_calls==0);
    quarantined(&f);
}
static void q18(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    for(unsigned i=0;i<NP04_CAPACITY;i++) post(&f,NP04_JOINED,t);
    CHECK(np04_signal_wifi_lost(&f.bus)==NP04_OK);
    CHECK((atomic_load(&f.bus.sticky)&NP04_FLAG_WIFI_LOST)!=0);
    CHECK(np04_post(&f.bus,ev(NP04_JOINED,t))==NP04_FULL);
    CHECK((atomic_load(&f.bus.sticky)&NP04_FLAG_OVERFLOW)!=0);
}
static void q19(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(np04_signal_wifi_lost(&f.bus)==NP04_OK);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    CHECK(f.owner.state==TP_DRAINING);
    tp_ticket x={0};
    CHECK(np04_owner_start(&f.bus,2,true,&x)==NP04_BLOCKED);
}
static void q20(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    CHECK(np04_signal_wifi_lost(&f.bus)==NP04_OK);
    prove(&f,t);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_DROPPED);
    CHECK(f.owner.state==TP_OFFLINE && f.owner.active_count==0);
}
static void q21(void) {
    fixture f; setup(&f);
    CHECK(np04_signal_fault(&f.bus)==NP04_OK);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    quarantined(&f);
}
static void q22(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    CHECK(np04_post(&f.bus,ev((np04_event_kind)90,t))==NP04_INVALID);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    quarantined(&f);
    fixture f2; setup(&f2);
    CHECK(np04_post(&f2.bus,ev(NP04_JOINED,(tp_ticket){0}))==NP04_INVALID);
    CHECK(np04_owner_step(&f2.bus)==NP04_QUARANTINED);
}
static void q23(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_OK);
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_BLOCKED);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    CHECK(f.owner.active_count==1);
}
static void q24(void) {
    fixture f; setup(&f); tp_ticket t={0};
    CHECK(np04_signal_wifi_lost(&f.bus)==NP04_OK);
    CHECK(np04_owner_start(&f.bus,1,true,&t)==NP04_BLOCKED);
    CHECK(f.owner.state==TP_OFFLINE && f.owner.active_count==0);
    fixture f2; setup(&f2);
    CHECK(np04_signal_fault(&f2.bus)==NP04_OK);
    CHECK(np04_owner_start(&f2.bus,1,true,&t)==NP04_QUARANTINED);
    CHECK(f2.owner.active_count==0);
}
static void q25(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    CHECK(np04_signal_wifi_lost(&f.bus)==NP04_OK);
    fake_http h={0};
    CHECK(np04_owner_run(&f.bus,t,&backend,&h)==NP04_QUARANTINED);
    CHECK(h.inits==0 && h.performs==0 && h.cleanups==0);
    quarantined(&f);
}
static void q26(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    CHECK(f.owner.active_count==1);
}
static void q27(void) {
    fixture f; setup(&f); tp_ticket t[TP_MAX_OPS];
    for(unsigned i=0;i<TP_MAX_OPS;i++) {
        t[i]=start(&f,i+1); (void)run(&f,t[i]);
    }
    for(unsigned i=TP_MAX_OPS;i>0;i--) {
        prove(&f,t[i-1]);
        CHECK(np04_owner_publish(&f.bus,t[i-1])==NP04_PUBLISHED);
    }
    CHECK(f.owner.active_count==0 && f.gate.active_count==0);
}
static void q28(void) {
    fixture f; setup(&f); tp_ticket old=start(&f,1); (void)run(&f,old);
    CHECK(np04_signal_wifi_lost(&f.bus)==NP04_OK);
    prove(&f,old);
    CHECK(np04_owner_publish(&f.bus,old)==NP04_DROPPED);
    /* Sticky loss prevents further admission even if direct NP01 activation
     * is attempted; replaying the old event is stale. */
    CHECK(tp_activate(&f.owner,true)==TP_OK);
    tp_ticket next={0};
    CHECK(np04_owner_start(&f.bus,2,true,&next)==NP04_BLOCKED);
    CHECK(f.owner.active_count==0);
    post(&f,NP04_JOINED,old);
    CHECK(np04_owner_step(&f.bus)==NP04_STALE);
}
static void q29(void) {
    fixture f; setup(&f);
    CHECK(np04_signal_fault(&f.bus)==NP04_OK);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    CHECK(np04_init(&f.bus,&f.executor,
          (np04_witness){joined,quiesced,&f.witness})==NP04_BLOCKED);
    CHECK((atomic_load(&f.bus.sticky)&NP04_FLAG_FAULT)!=0);
}

typedef struct {
    np04_bus *bus;
    tp_ticket tickets[TP_MAX_OPS];
    unsigned count;
    atomic_bool done;
    atomic_uint *failures;
} stress_ctx;
static void *stress_producer(void *arg) {
    stress_ctx *s=arg;
    for (unsigned i=0;i<s->count;i++) {
        /* Single producer; consumer only increases read cursor.
         * A free slot observed here stays free until THIS producer writes. */
        while ((unsigned)(atomic_load_explicit(&s->bus->write,memory_order_relaxed) -
                          atomic_load_explicit(&s->bus->read,memory_order_acquire))
                          >= NP04_CAPACITY-1U) sched_yield();
        if (np04_post(s->bus,ev(NP04_JOINED,s->tickets[i%TP_MAX_OPS]))!=NP04_OK)
            atomic_fetch_add(s->failures,1U);
    }
    atomic_store_explicit(&s->done,true,memory_order_release);
    return NULL;
}
static void q30(void) {
    fixture f; setup(&f);
    stress_ctx ctx={0}; ctx.bus=&f.bus; ctx.count=30000;
    atomic_uint failures=ATOMIC_VAR_INIT(0);
    ctx.failures=&failures; atomic_init(&ctx.done,false);
    f.witness.expected_count=TP_MAX_OPS;
    for(unsigned i=0;i<TP_MAX_OPS;i++) {
        ctx.tickets[i]=start(&f,i+1);
        f.witness.expected[i]=ctx.tickets[i];
    }
    f.witness.join_result=NP04_PROOF_PENDING;
    pthread_t producer;
    CHECK(pthread_create(&producer,NULL,stress_producer,&ctx)==0);
    for (unsigned processed=0;processed<ctx.count;) {
        const np04_status result=np04_owner_step(&f.bus);
        if(result==NP04_EMPTY) { sched_yield(); continue; }
        CHECK(result==NP04_WAIT);
        ++processed;
    }
    CHECK(pthread_join(producer,NULL)==0);
    CHECK(atomic_load(&ctx.done));
    CHECK(atomic_load(&failures)==0);
    CHECK(atomic_load(&f.bus.sticky)==0);
    CHECK(f.witness.seen==ctx.count && f.witness.joined_calls==ctx.count);
    CHECK(atomic_load(&f.bus.read)==atomic_load(&f.bus.write));
}
/* Supplemental security review tests, intentionally after frozen oracle. */
static void r34_wrap(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    atomic_store(&f.bus.read,UINT_MAX-3U);
    atomic_store(&f.bus.write,UINT_MAX-3U);
    f.witness.join_result=NP04_PROOF_PENDING;
    for (unsigned i=0;i<14;i++) {
        post(&f,NP04_JOINED,t);
        CHECK(np04_owner_step(&f.bus)==NP04_WAIT);
    }
    CHECK(atomic_load(&f.bus.sticky)==0);
    CHECK(atomic_load(&f.bus.read)==atomic_load(&f.bus.write));
}
static void r35_reenter(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    f.witness.reenter=&f.bus;
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    quarantined(&f);
}

static void r36_fault_while_probing(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1); (void)run(&f,t);
    f.witness.fault_during_probe=&f.bus;
    post(&f,NP04_JOINED,t);
    CHECK(np04_owner_step(&f.bus)==NP04_QUARANTINED);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_QUARANTINED);
    quarantined(&f);
}
static void r37_wifi_during_perform(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,1);
    fake_http http={0}; http.inject_wifi=&f.bus;
    CHECK(np04_owner_run(&f.bus,t,&backend,&http)==NP04_WAIT);
    CHECK(http.inits==1 && http.performs==1 && http.cleanups==1);
    CHECK(f.owner.state==TP_DRAINING);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_WAIT);
    prove(&f,t);
    CHECK(np04_owner_publish(&f.bus,t)==NP04_DROPPED);
    CHECK(f.owner.state==TP_OFFLINE);
}

typedef void (*testfn)(void);
int main(void) {
    const testfn tests[]={
        q01,q02,q03,q04,q05,q06,q07,q08,q09,q10,
        q11,q12,q13,q14,q15,q16,q17,q18,q19,q20,
        q21,q22,q23,q24,q25,q26,q27,q28,q29,q30
    };
    for (unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);i++) {
        tests[i](); printf("Q%02u PASS\n",i+1);
    }
    r34_wrap(); puts("R34 PASS (uint cursor wrap)");
    r35_reenter(); puts("R35 PASS (owner reentry quarantined)");
    r36_fault_while_probing(); puts("R36 PASS (fault during witness)");
    r37_wifi_during_perform(); puts("R37 PASS (loss during mock I/O)");
    puts("Q01-Q30, R34-R37 PASS; Q31/Q32 tool gates, Q33 regressions separate");
    return 0;
}
