#include "../mpsc_owner.h"
#include "../sdk_queue.h"

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,#e); exit(1); } } while (0)

/* FreeRTOS queue API test double, protected by pthread mutex.
 * It does NOT claim to implement FreeRTOS scheduling semantics. */
struct host_fake_queue {
    pthread_mutex_t mu;
    np04_event entries[NP05_CAPACITY];
    unsigned read,write,used;
    bool send_full,send_fault,recv_fault,create_fail;
    unsigned create_calls,send_calls,recv_calls;
    unsigned seen[12001];
};
static struct host_fake_queue fq={.mu=PTHREAD_MUTEX_INITIALIZER};
static void fake_reset(void) {
    pthread_mutex_lock(&fq.mu);
    fq.read=fq.write=fq.used=0;
    fq.send_full=fq.send_fault=fq.recv_fault=fq.create_fail=false;
    fq.create_calls=fq.send_calls=fq.recv_calls=0;
    memset(fq.seen,0,sizeof(fq.seen));
    pthread_mutex_unlock(&fq.mu);
}
QueueHandle_t xQueueCreateStatic(UBaseType_t count,UBaseType_t size,
                                 unsigned char *storage,StaticQueue_t *q) {
    pthread_mutex_lock(&fq.mu);
    ++fq.create_calls;
    CHECK(count==NP05_CAPACITY && size==sizeof(np04_event));
    CHECK(storage!=NULL && q!=NULL);
    const bool failure=fq.create_fail;
    pthread_mutex_unlock(&fq.mu);
    return failure ? NULL : &fq;
}
BaseType_t xQueueSendToBack(QueueHandle_t q,const void *ev,TickType_t ticks) {
    CHECK(q==&fq && ev!=NULL && ticks==0);
    pthread_mutex_lock(&fq.mu);
    ++fq.send_calls;
    BaseType_t result=errQUEUE_FULL;
    if (!fq.send_fault && !fq.send_full && fq.used<NP05_CAPACITY) {
        fq.entries[fq.write++ % NP05_CAPACITY]=*(const np04_event *)ev;
        ++fq.used; result=pdPASS;
    } else if (fq.send_fault) result=-2;
    pthread_mutex_unlock(&fq.mu);
    return result;
}
BaseType_t xQueueReceive(QueueHandle_t q,void *ev,TickType_t ticks) {
    CHECK(q==&fq && ev!=NULL && ticks==0);
    pthread_mutex_lock(&fq.mu);
    ++fq.recv_calls;
    BaseType_t result=pdFALSE;
    if (fq.recv_fault) result=-2;
    else if (fq.used>0) {
        *(np04_event *)ev=fq.entries[fq.read++ % NP05_CAPACITY];
        --fq.used;
        const np04_event *e=(const np04_event *)ev;
        if (e->ticket.serial<=12000)
            ++fq.seen[e->ticket.serial];
        result=pdTRUE;
    }
    pthread_mutex_unlock(&fq.mu);
    return result;
}
typedef struct {
    unsigned count;
    np04_proof join_result;
    np04_proof quiet_result;
} mock_witness;
static np04_proof witness_join(void *context,tp_ticket t) {
    mock_witness *w=(mock_witness *)context;
    CHECK(t.serial!=0); ++w->count;
    return w->join_result;
}
static np04_proof witness_quiet(void *context,tp_ticket t) {
    mock_witness *w=(mock_witness *)context;
    CHECK(t.serial!=0); ++w->count;
    return w->quiet_result;
}
typedef struct {
    tp_owner o;
    np02_gate g;
    np03_executor ex;
    np04_bus spsc;
    np05_mailbox mail;
    np05_sdk_queue sdk;
    mock_witness witness;
} fixture;
static void setup(fixture *f) {
    *f=(fixture){0};
    fake_reset();
    CHECK(tp_init(&f->o)==TP_OK);
    CHECK(np02_init(&f->g,&f->o)==NP02_OK);
    CHECK(np03_init(&f->ex,&f->g)==NP03_OK);
    CHECK(np04_init(&f->spsc,&f->ex,
          (np04_witness){witness_join,witness_quiet,&f->witness})==NP04_OK);
    CHECK(np05_sdk_queue_init(&f->sdk));
    CHECK(np05_init(&f->mail,&f->spsc,
          np05_sdk_queue_backend(&f->sdk))==NP05_OK);
    CHECK(tp_activate(&f->o,true)==TP_OK);
}
static np04_event event(np04_event_kind kind,tp_ticket t) {
    return (np04_event){kind,t};
}
static tp_ticket start(fixture *f,unsigned owner_id) {
    tp_ticket t={0};
    CHECK(np05_owner_start(&f->mail,owner_id,true,&t)==NP05_OK);
    CHECK(tp_can_send(&f->o,t));
    return t;
}
static void quarantined(fixture *f) {
    CHECK(f->o.state==TP_QUARANTINED);
    CHECK(tp_activate(&f->o,true)==TP_QUARANTINED_RESULT);
}
typedef struct {
    int handle;
    unsigned count;
    unsigned close_calls;
    unsigned cleanup_calls;
    np05_mailbox *wifi_on_perform;
    np05_mailbox *fault_on_perform;
    np05_mailbox *reenter_on_perform;
    tp_ticket reenter_ticket;
} http_fake;
static void *h_init(void *c) { http_fake *h=c; ++h->count; return &h->handle; }
static int h_perf(void *c,void *p) {
    http_fake *h=c; CHECK(p==&h->handle); ++h->count;
    if (h->wifi_on_perform != NULL)
        CHECK(np05_signal_wifi_lost(h->wifi_on_perform)==NP05_OK);
    if (h->fault_on_perform != NULL)
        CHECK(np05_signal_fault(h->fault_on_perform)==NP05_OK);
    if (h->reenter_on_perform != NULL)
        CHECK(np05_owner_publish(h->reenter_on_perform,h->reenter_ticket)==
              NP05_QUARANTINED);
    return 0;
}
static tp_outcome h_class(void *c,void *p) { http_fake *h=c; CHECK(p==&h->handle); ++h->count; return TP_KNOWN_SUCCESS; }
static int h_close(void *c,void *p) {
    http_fake *h=c; CHECK(p==&h->handle); ++h->count; ++h->close_calls;
    return 0;
}
static int h_cleanup(void *c,void *p) {
    http_fake *h=c; CHECK(p==&h->handle); ++h->count; ++h->cleanup_calls;
    return 0;
}
static const np03_http_backend http_backend={h_init,h_perf,h_class,h_close,h_cleanup};
static void run(fixture *f,tp_ticket t) {
    http_fake h={0};
    CHECK(np05_owner_run(&f->mail,t,&http_backend,&h)==NP05_WAIT);
    CHECK(h.count==5);
}
static void post(fixture *f,np04_event_kind k,tp_ticket t) {
    CHECK(np05_post(&f->mail,event(k,t))==NP05_OK);
}
static void proofs(fixture *f,tp_ticket t) {
    post(f,NP04_JOINED,t);
    CHECK(np05_owner_pump(&f->mail)==NP05_OK);
    post(f,NP04_QUIESCED,t);
    CHECK(np05_owner_pump(&f->mail)==NP05_OK);
}
static void m01(void) {
    fixture f; setup(&f);
    CHECK(atomic_load(&f.mail.sticky)==0);
    CHECK(f.sdk.initialized && f.sdk.handle!=NULL);
}
static void m02(void) {
    np05_mailbox m={0};
    CHECK(np05_post(NULL,event(NP04_JOINED,(tp_ticket){1,1,1}))==NP05_INVALID);
    CHECK(np05_owner_pump(&m)==NP05_INVALID);
    CHECK(np05_init(&m,NULL,(np05_queue_backend){0})==NP05_INVALID);
}
static void m03(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    CHECK(np05_init(&f.mail,&f.spsc,
          np05_sdk_queue_backend(&f.sdk))==NP05_BLOCKED);
    CHECK(tp_can_send(&f.o,t));
}
static void m04(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(fq.send_calls==1 && fq.used==1);
    CHECK(np05_owner_pump(&f.mail)==NP05_OK && fq.used==0);
    CHECK(f.witness.count==1);
}
static void m05(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    post(&f,NP04_JOINED,t); post(&f,NP04_QUIESCED,t);
    CHECK(np05_owner_pump(&f.mail)==NP05_OK);
    CHECK(np05_owner_pump(&f.mail)==NP05_OK);
    CHECK(f.witness.count==2);
}
static void m06(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    proofs(&f,t);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_PUBLISHED);
    CHECK(f.o.active_count==0);
}
static void m07(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    post(&f,NP04_JOINED,t); CHECK(np05_owner_pump(&f.mail)==NP05_OK);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_WAIT);
    CHECK(f.o.active_count==1);
}
static void m08(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    fq.send_full=true;
    CHECK(np05_post(&f.mail,event(NP04_JOINED,t))==NP05_FULL);
    CHECK((atomic_load(&f.mail.sticky)&NP05_STICKY_OVERFLOW)!=0);
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    quarantined(&f);
}
static void m09(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    fq.send_fault=true;
    CHECK(np05_post(&f.mail,event(NP04_JOINED,t))==NP05_QUARANTINED);
    CHECK((atomic_load(&f.mail.sticky)&NP05_STICKY_FAULT)!=0);
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
}
static void m10(void) {
    fixture f; setup(&f); fq.recv_fault=true;
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    quarantined(&f);
}
static void m11(void) {
    fixture f; setup(&f);
    CHECK(np05_owner_pump(&f.mail)==NP05_EMPTY);
    CHECK(f.o.state==TP_ONLINE);
}
static void m12(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    fq.send_full=true;
    CHECK(np05_post(&f.mail,event(NP04_JOINED,t))==NP05_FULL);
    CHECK(np05_signal_wifi_lost(&f.mail)==NP05_OK);
    CHECK((atomic_load(&f.mail.sticky)&(NP05_STICKY_OVERFLOW|NP05_STICKY_WIFI))==
          (NP05_STICKY_OVERFLOW|NP05_STICKY_WIFI));
}
static void m13(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    post(&f,NP04_JOINED,t);
    CHECK(np05_signal_wifi_lost(&f.mail)==NP05_OK);
    CHECK(np05_owner_pump(&f.mail)==NP05_OK);
    CHECK(f.o.state==TP_DRAINING);
    tp_ticket next={0};
    CHECK(np05_owner_start(&f.mail,8,true,&next)==NP05_BLOCKED);
}
static void m14(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    CHECK(np05_signal_wifi_lost(&f.mail)==NP05_OK);
    proofs(&f,t);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_DROPPED);
    CHECK(f.o.state==TP_OFFLINE);
}
static void m15(void) {
    fixture f; setup(&f);
    CHECK(np05_signal_fault(&f.mail)==NP05_OK);
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    quarantined(&f);
}
static void m16(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    CHECK(np05_post(&f.mail,event((np04_event_kind)99,t))==NP05_INVALID);
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    fixture g; setup(&g);
    CHECK(np05_post(&g.mail,event(NP04_JOINED,(tp_ticket){0}))==NP05_INVALID);
    CHECK(np05_owner_pump(&g.mail)==NP05_QUARANTINED);
}
static void m17(void) {
    fixture f; setup(&f); tp_ticket old=start(&f,7); run(&f,old);
    proofs(&f,old); CHECK(np05_owner_publish(&f.mail,old)==NP05_PUBLISHED);
    tp_ticket newer=start(&f,8);
    const unsigned wc=f.witness.count;
    post(&f,NP04_JOINED,old);
    CHECK(np05_owner_pump(&f.mail)==NP05_STALE);
    CHECK(f.witness.count==wc && tp_can_send(&f.o,newer));
}
static void m18(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    tp_ticket wrong=t; ++wrong.owner_id;
    post(&f,NP04_JOINED,wrong);
    CHECK(np05_owner_pump(&f.mail)==NP05_STALE);
    wrong=t; ++wrong.serial;
    post(&f,NP04_JOINED,wrong);
    CHECK(np05_owner_pump(&f.mail)==NP05_STALE);
    wrong=t; ++wrong.epoch;
    post(&f,NP04_JOINED,wrong);
    CHECK(np05_owner_pump(&f.mail)==NP05_STALE);
    CHECK(f.witness.count==0 && tp_can_send(&f.o,t));
}
static void m19(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    post(&f,NP04_DEADLINE,t);
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    quarantined(&f);
}
static void m20(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7),wrong=t;
    ++wrong.serial; post(&f,NP04_DEADLINE,wrong);
    CHECK(np05_owner_pump(&f.mail)==NP05_STALE);
    CHECK(tp_can_send(&f.o,t));
}
static void m21(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    f.witness.join_result=NP04_PROOF_PENDING;
    post(&f,NP04_JOINED,t); CHECK(np05_owner_pump(&f.mail)==NP05_WAIT);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_WAIT);
    f.witness.join_result=NP04_PROOF_VERIFIED;
    proofs(&f,t);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_PUBLISHED);
}
static void m22(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    f.witness.join_result=NP04_PROOF_FAILED;
    post(&f,NP04_JOINED,t); CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    quarantined(&f);
}
static void m23(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    post(&f,NP04_QUIESCED,t);
    CHECK(np05_owner_pump(&f.mail)==NP05_BLOCKED);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_WAIT);
}
static void m24(void) {
    fixture f; setup(&f); tp_ticket t={0};
    CHECK(np05_signal_wifi_lost(&f.mail)==NP05_OK);
    CHECK(np05_owner_start(&f.mail,7,true,&t)==NP05_BLOCKED);
    CHECK(f.o.active_count==0);
}
static void m25(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    CHECK(np05_signal_wifi_lost(&f.mail)==NP05_OK);
    http_fake h={0};
    CHECK(np05_owner_run(&f.mail,t,&http_backend,&h)==NP05_QUARANTINED);
    CHECK(h.count==0);
}
static void m26(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7); run(&f,t);
    proofs(&f,t);
    CHECK(np05_signal_fault(&f.mail)==NP05_OK);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_QUARANTINED);
    CHECK(f.o.active_count==1);
}
static void m27(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    fq.recv_fault=true;
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
    CHECK(np05_post(&f.mail,event(NP04_JOINED,t))==NP05_QUARANTINED);
    quarantined(&f);
}
/* Multi producer stress with pre-reserved outstanding capacity.
 * Producers do not retry an actual full queue: credits bound occupancy. */
typedef struct {
    np05_mailbox *m;
    atomic_uint *credits;
    atomic_uint *next;
    unsigned count;
    atomic_uint *errors;
} producer_ctx;
static void *producer(void *arg) {
    producer_ctx *p=(producer_ctx *)arg;
    for(unsigned i=0;i<p->count;i++) {
        for (;;) {
            unsigned outstanding=atomic_load(p->credits);
            if (outstanding>=4U) { sched_yield(); continue; }
            if (atomic_compare_exchange_weak(p->credits,&outstanding,
                                             outstanding+1U)) break;
        }
        const unsigned serial=atomic_fetch_add(p->next,1U)+1U;
        const tp_ticket ticket={1U,serial,42U};
        if (np05_post(p->m,event(NP04_JOINED,ticket))!=NP05_OK)
            atomic_fetch_add(p->errors,1U);
    }
    return NULL;
}
static void m28(void) {
    fixture f; setup(&f);
    atomic_uint credits=ATOMIC_VAR_INIT(0),next=ATOMIC_VAR_INIT(0);
    atomic_uint errors=ATOMIC_VAR_INIT(0);
    producer_ctx ctx={&f.mail,&credits,&next,3000U,&errors};
    pthread_t p[4];
    for(unsigned i=0;i<4;i++)
        CHECK(pthread_create(&p[i],NULL,producer,&ctx)==0);
    unsigned done=0;
    while(done<12000U) {
        const np05_status r=np05_owner_pump(&f.mail);
        if (r==NP05_EMPTY) { sched_yield(); continue; }
        CHECK(r==NP05_STALE);
        atomic_fetch_sub(&credits,1U);
        ++done;
    }
    for(unsigned i=0;i<4;i++) CHECK(pthread_join(p[i],NULL)==0);
    CHECK(atomic_load(&credits)==0 && atomic_load(&errors)==0);
    CHECK(atomic_load(&next)==12000U);
    CHECK(atomic_load(&f.mail.sticky)==0);
    for(unsigned i=1;i<=12000U;i++) CHECK(fq.seen[i]==1U);
}
static void m29(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    for(unsigned i=0;i<NP05_CAPACITY;i++) post(&f,NP04_JOINED,t);
    CHECK(np05_post(&f.mail,event(NP04_JOINED,t))==NP05_FULL);
    CHECK((atomic_load(&f.mail.sticky)&NP05_STICKY_OVERFLOW)!=0);
    CHECK(np05_owner_pump(&f.mail)==NP05_QUARANTINED);
}
static void m30(void) {
    fake_reset();
    np05_sdk_queue q={0};
    CHECK(np05_sdk_queue_init(&q));
    CHECK(fq.create_calls==1 && q.handle!=NULL);
    CHECK(!np05_sdk_queue_init(&q));
    CHECK(fq.create_calls==1);
}
static void m31(void) {
    fake_reset(); np05_sdk_queue q={0};
    CHECK(np05_sdk_queue_init(&q));
    np05_queue_backend b=np05_sdk_queue_backend(&q);
    np04_event e=event(NP04_JOINED,(tp_ticket){1,2,3}),out={0};
    CHECK(b.recv_zero_wait(b.context,&out)==NP05_RECV_EMPTY);
    CHECK(b.send_zero_wait(b.context,&e)==NP05_SEND_OK);
    CHECK(b.recv_zero_wait(b.context,&out)==NP05_RECV_OK);
    CHECK(out.ticket.serial==2);
    fq.send_fault=true;
    CHECK(b.send_zero_wait(b.context,&e)==NP05_SEND_FAULT);
    fq.send_fault=false; fq.send_full=true;
    CHECK(b.send_zero_wait(b.context,&e)==NP05_SEND_FULL);
    fq.recv_fault=true;
    CHECK(b.recv_zero_wait(b.context,&out)==NP05_RECV_FAULT);
}
static void m32(void) {
    fake_reset(); np05_sdk_queue q={0};
    np05_queue_backend b=np05_sdk_queue_backend(&q);
    np04_event e=event(NP04_JOINED,(tp_ticket){1,2,3});
    CHECK(b.send_zero_wait(b.context,&e)==NP05_SEND_FAULT);
    CHECK(b.recv_zero_wait(b.context,&e)==NP05_RECV_FAULT);
    CHECK(fq.send_calls==0 && fq.recv_calls==0);
    CHECK(!np05_sdk_queue_init(NULL));
    fq.create_fail=true;
    CHECK(!np05_sdk_queue_init(&q));
    CHECK(q.handle==NULL && !q.initialized);
}
/* Supplemental security-review oracles, added after frozen M01-M36. */
static void r37_wifi_during_http_perform(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    http_fake h={0}; h.wifi_on_perform=&f.mail;
    CHECK(np05_owner_run(&f.mail,t,&http_backend,&h)==NP05_WAIT);
    CHECK(h.count==5);
    /* The owner must have processed the sticky loss on return, rather
     * than merely forwarding it to NP04's sticky word. */
    CHECK(f.o.state==TP_DRAINING);
    proofs(&f,t);
    CHECK(np05_owner_publish(&f.mail,t)==NP05_DROPPED);
    CHECK(f.o.state==TP_OFFLINE);
}
static void r38_fault_during_http_perform(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    http_fake h={0}; h.fault_on_perform=&f.mail;
    CHECK(np05_owner_run(&f.mail,t,&http_backend,&h)==NP05_QUARANTINED);
    CHECK(h.count==5);
    quarantined(&f);
}
static void r39_reentrant_owner_during_http_perform(void) {
    fixture f; setup(&f); tp_ticket t=start(&f,7);
    http_fake h={0}; h.reenter_on_perform=&f.mail; h.reenter_ticket=t;
    CHECK(np05_owner_run(&f.mail,t,&http_backend,&h)==NP05_QUARANTINED);
    /* Reentry quarantines during perform. No application classification
     * is allowed afterward, but the handle must close and cleanup once. */
    CHECK(h.count==4 && h.close_calls==1 && h.cleanup_calls==1);
    quarantined(&f);
}

typedef void (*testfn)(void);
int main(void) {
    const testfn tests[]={
        m01,m02,m03,m04,m05,m06,m07,m08,m09,m10,
        m11,m12,m13,m14,m15,m16,m17,m18,m19,m20,
        m21,m22,m23,m24,m25,m26,m27,m28,m29,m30,
        m31,m32
    };
    for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);i++) {
        tests[i]();
        printf("M%02u PASS\n",i+1);
    }
    r37_wifi_during_http_perform(); puts("R37 PASS");
    r38_fault_during_http_perform(); puts("R38 PASS");
    r39_reentrant_owner_during_http_perform(); puts("R39 PASS");
    puts("M01-M32 frozen + R37-R39 review; M33-M36 external tool gates");
    return 0;
}
