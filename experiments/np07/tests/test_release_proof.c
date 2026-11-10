#include "../release_proof.h"
#include "../sdk_event_release.h"

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %s:%d %s\n", \
    __FILE__,__LINE__,#x); exit(1); } } while(0)

typedef struct {
    int init_calls,perform_calls,classify_calls,close_calls,cleanup_calls;
    int init_fail,perform_rc,close_rc,cleanup_rc;
    tp_outcome outcome;
    int handle;
    bool disposed;
    char order[16];
    unsigned used;
} fake_http;

static void append(fake_http *h,char c) {
    CHECK(h->used+1U<sizeof(h->order));
    h->order[h->used++]=c;
    h->order[h->used]='\0';
}
static void *fake_init(void *context) {
    fake_http *f=context;
    ++f->init_calls; append(f,'I');
    return f->init_fail?NULL:&f->handle;
}
static int fake_perform(void *context,void *handle) {
    fake_http *f=context;
    CHECK(handle==&f->handle && !f->disposed);
    ++f->perform_calls; append(f,'P');
    return f->perform_rc;
}
static tp_outcome fake_classify(void *context,void *handle) {
    fake_http *f=context;
    CHECK(handle==&f->handle && !f->disposed);
    ++f->classify_calls; append(f,'V');
    return f->outcome;
}
static int fake_close(void *context,void *handle) {
    fake_http *f=context;
    CHECK(handle==&f->handle && !f->disposed);
    ++f->close_calls; append(f,'C');
    return f->close_rc;
}
static int fake_cleanup(void *context,void *handle) {
    fake_http *f=context;
    CHECK(handle==&f->handle && !f->disposed);
    ++f->cleanup_calls; append(f,'D');
    f->disposed=true;
    return f->cleanup_rc;
}
static const np03_http_backend fake_backend={
    fake_init,fake_perform,fake_classify,fake_close,fake_cleanup
};

typedef struct {
    tp_owner owner;
    np02_gate gate;
    np03_executor executor;
    np06_session session;
    np07_release proof;
    np07_http_trace tracker;
    fake_http http;
    tp_ticket t;
} fixture;
static void setup(fixture *f) {
    memset(f,0,sizeof(*f));
    f->http.outcome=TP_KNOWN_SUCCESS;
    CHECK(tp_init(&f->owner)==TP_OK);
    CHECK(np02_init(&f->gate,&f->owner)==NP02_OK);
    CHECK(np03_init(&f->executor,&f->gate)==NP03_OK);
    CHECK(np06_init(&f->session)==NP06_OK);
    CHECK(tp_activate(&f->owner,true)==TP_OK);
    CHECK(tp_start(&f->owner,13,true,&f->t)==TP_OK);
    CHECK(np02_attach(&f->gate,f->t)==NP02_OK);
    CHECK(np03_bind(&f->executor,f->t)==NP03_OK);
    CHECK(np06_bind(&f->session,f->t,100U,50U)==NP06_OK);
    CHECK(np07_arm(&f->proof,&f->session,f->t)==NP07_OK);
    f->tracker=(np07_http_trace){
        .ledger=&f->proof,.ticket=f->t,
        .delegate=fake_backend,.delegate_context=&f->http
    };
}
static np03_status run_http(fixture *f) {
    CHECK(np06_worker_begin(&f->session,f->t)==NP06_OK);
    const np03_status result=np03_run_once(&f->executor,f->t,
                         np07_trace_backend(),&f->tracker);
    const np07_status recorded=np07_note_run(&f->proof,f->t,result);
    if (result==NP03_AWAIT_EXTERNAL_PROOFS)
        CHECK(recorded==NP07_OK);
    else CHECK(recorded==NP07_QUARANTINED);
    CHECK(np06_worker_park(&f->session,f->t)==NP06_OK);
    return result;
}
static void good_http(fixture *f) {
    CHECK(run_http(f)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(strcmp(f->http.order,"IPVCD")==0);
    CHECK(f->http.init_calls==1 && f->http.perform_calls==1 &&
          f->http.classify_calls==1 && f->http.close_calls==1 &&
          f->http.cleanup_calls==1);
}
static void stop(fixture *f) {
    CHECK(np06_owner_stop(&f->session,f->t)==NP06_OK);
}
static unsigned unregs;
static esp_err_t unreg_rc=ESP_OK;
static int unreg_object;
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t base,
                  int32_t id,esp_event_handler_instance_t instance) {
    CHECK(base!=NULL && id==7 && instance==&unreg_object);
    ++unregs;
    return unreg_rc;
}
static void unregister_host(fixture *f) {
    unreg_rc=ESP_OK;
    const unsigned before=unregs;
    CHECK(np07_sdk_unregister(&f->proof,f->t,
          "NP07_TEST_BASE",7,&unreg_object)==NP07_WAIT);
    CHECK(unregs==before+1U);
    CHECK((np07_evidence(&f->proof)&NP07_UNREGISTERED)!=0U);
}
static void barrier_host(fixture *f) {
    /* Only synthetic test harness can declare external callback drain.
     * The actual sdk port intentionally returns PENDING. */
    CHECK(np07_note_barrier(&f->proof,f->t,true)==NP07_OK);
}
static void quarantine(fixture *f) {
    CHECK((np07_evidence(&f->proof)&NP07_FATAL)!=0U ||
          np06_get_phase(&f->session)==NP06_DEAD);
    CHECK(np07_owner_verify(&f->proof,f->t)==NP07_QUARANTINED);
}
static void full(fixture *f) {
    good_http(f); stop(f); unregister_host(f); barrier_host(f);
    CHECK(np07_owner_verify(&f->proof,f->t)==NP07_ELIGIBLE);
    CHECK(np06_get_phase(&f->session)==NP06_RELEASE_CANDIDATE);
}

static void p01(void) {
    np07_release g={0};
    CHECK(np07_evidence(&g)==0U);
    CHECK(np07_owner_verify(&g,(tp_ticket){1,2,3})==NP07_INVALID);
    CHECK(np07_arm(NULL,NULL,(tp_ticket){0})==NP07_INVALID);
    CHECK(np07_arm(&g,NULL,(tp_ticket){0})==NP07_INVALID);
}
static void p02(void) {
    fixture f; setup(&f);
    CHECK(f.proof.armed && f.proof.session==&f.session);
    CHECK(np07_evidence(&f.proof)==0U);
}
static void p03(void) {
    fixture f; setup(&f);
    CHECK(np07_arm(&f.proof,&f.session,f.t)==NP07_BLOCKED);
    tp_ticket bad=f.t; ++bad.owner_id;
    CHECK(np07_note_created(&f.proof,bad)==NP07_STALE);
    CHECK(np07_evidence(&f.proof)==0U);
}
static void p04(void) {
    fixture f; setup(&f); good_http(&f);
    CHECK(np07_evidence(&f.proof)&NP07_NP03_RUN_OK);
    CHECK(f.executor.slots[0].phase==NP03_SLOT_CLEANED);
}
static void p05(void) {
    fixture f; setup(&f); good_http(&f);
    unsigned bits=np07_evidence(&f.proof);
    CHECK((bits&(NP07_CLOSE_OK|NP07_CLEANUP_OK))==
                (NP07_CLOSE_OK|NP07_CLEANUP_OK));
}
static void p06(void) {
    fixture f; setup(&f); f.http.close_rc=-1;
    CHECK(run_http(&f)==NP03_QUARANTINED);
    CHECK(strcmp(f.http.order,"IPVCD")==0);
    CHECK(f.http.cleanup_calls==1);
    CHECK((np07_evidence(&f.proof)&NP07_CLOSE_OK)==0U);
    CHECK(np07_evidence(&f.proof)&NP07_CLEANUP_OK);
    stop(&f); quarantine(&f);
}
static void p07(void) {
    fixture f; setup(&f); f.http.cleanup_rc=-1;
    CHECK(run_http(&f)==NP03_QUARANTINED);
    CHECK(f.http.close_calls==1 && f.http.cleanup_calls==1);
    CHECK(np07_evidence(&f.proof)&NP07_CLOSE_OK);
    CHECK((np07_evidence(&f.proof)&NP07_CLEANUP_OK)==0U);
    stop(&f); quarantine(&f);
}
static void p08(void) {
    fixture f; setup(&f); f.http.perform_rc=-1;
    CHECK(run_http(&f)==NP03_QUARANTINED);
    CHECK(strcmp(f.http.order,"IPCD")==0);
    CHECK((np07_evidence(&f.proof)&NP07_NP03_RUN_OK)==0U);
    stop(&f); quarantine(&f);
}
static void p09(void) {
    fixture f; setup(&f); f.http.outcome=TP_AMBIGUOUS;
    CHECK(run_http(&f)==NP03_QUARANTINED);
    CHECK(strcmp(f.http.order,"IPVCD")==0);
    stop(&f); quarantine(&f);
}
static void p10(void) {
    fixture f; setup(&f); f.http.init_fail=1;
    CHECK(run_http(&f)==NP03_QUARANTINED);
    CHECK(strcmp(f.http.order,"I")==0);
    CHECK(f.http.close_calls==0 && f.http.cleanup_calls==0);
    stop(&f); quarantine(&f);
}
static void p11(void) {
    fixture f; setup(&f); good_http(&f);
    CHECK(np07_note_created(&f.proof,f.t)==NP07_QUARANTINED);
    CHECK(np07_note_close(&f.proof,f.t,true)==NP07_QUARANTINED);
    CHECK(np07_note_cleanup(&f.proof,f.t,true)==NP07_QUARANTINED);
    quarantine(&f);
}
static void p12(void) {
    fixture f; setup(&f);
    CHECK(np07_note_cleanup(&f.proof,f.t,true)==NP07_QUARANTINED);
    quarantine(&f);
    fixture g; setup(&g);
    CHECK(np07_note_close(&g.proof,g.t,true)==NP07_QUARANTINED);
    quarantine(&g);
}
static void p13(void) {
    fixture f; setup(&f);
    CHECK(np06_worker_begin(&f.session,f.t)==NP06_OK);
    CHECK(np07_note_created(&f.proof,f.t)==NP07_OK);
    CHECK(np07_note_close(&f.proof,f.t,true)==NP07_OK);
    CHECK(np07_note_cleanup(&f.proof,f.t,true)==NP07_OK);
    CHECK(np07_note_run(&f.proof,f.t,NP03_REJECT)==NP07_QUARANTINED);
    CHECK(np06_worker_park(&f.session,f.t)==NP06_OK);
    stop(&f); quarantine(&f);
}
static void p14(void) {
    fixture f; setup(&f); good_http(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
    CHECK(np06_get_phase(&f.session)==NP06_PARKED);
}
static void p15(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
}
static void p16(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
    CHECK((np07_evidence(&f.proof)&NP07_CALLBACKS_DRAINED)==0U);
}
static void p17(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    CHECK(np07_note_barrier(&f.proof,f.t,true)==NP07_BLOCKED);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
}
static void p18(void) {
    fixture f; setup(&f);
    CHECK(np06_worker_begin(&f.session,f.t)==NP06_OK);
    CHECK(np06_callback_enter(&f.session,f.t)==NP06_OK);
    const np03_status result=np03_run_once(&f.executor,f.t,
                         np07_trace_backend(),&f.tracker);
    CHECK(result==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np07_note_run(&f.proof,f.t,result)==NP07_OK);
    CHECK(np06_worker_park(&f.session,f.t)==NP06_OK);
    stop(&f); unregister_host(&f);
    CHECK(np07_note_barrier(&f.proof,f.t,true)==NP07_WAIT);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
    CHECK(np06_callback_leave(&f.session,f.t)==NP06_OK);
    barrier_host(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
}
static void p19(void) {
    fixture f; setup(&f); full(&f);
    CHECK(f.executor.slots[0].phase==NP03_SLOT_CLEANED);
    CHECK(f.owner.active_count==1U);
}
static void p20(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unreg_rc=ESP_FAIL; unsigned previous=unregs;
    CHECK(np07_sdk_unregister(&f.proof,f.t,
          "NP07_TEST_BASE",7,&unreg_object)==NP07_QUARANTINED);
    CHECK(unregs==previous+1U);
    quarantine(&f);
    unreg_rc=ESP_OK;
}
static void p21(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    tp_ticket bad=f.t; ++bad.epoch;
    CHECK(np07_note_unregistered(&f.proof,bad,true)==NP07_STALE);
    bad=f.t; ++bad.serial;
    CHECK(np07_note_barrier(&f.proof,bad,true)==NP07_STALE);
    bad=f.t; ++bad.owner_id;
    CHECK(np07_owner_verify(&f.proof,bad)==NP07_STALE);
    CHECK((np07_evidence(&f.proof)&NP07_FATAL)==0U);
}
static void p22(void) {
    fixture f; setup(&f); full(&f);
    CHECK(np07_arm(&f.proof,&f.session,f.t)==NP07_BLOCKED);
    tp_ticket new_ticket=f.t; ++new_ticket.epoch;
    CHECK(np07_note_run(&f.proof,new_ticket,NP03_AWAIT_EXTERNAL_PROOFS)
           ==NP07_STALE);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
}
static void p23(void) {
    fixture f; setup(&f); full(&f);
    CHECK(np06_callback_enter(&f.session,f.t)==NP06_BLOCKED);
    CHECK(np06_callback_count(&f.session)==0U);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
}
static void p24(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    CHECK(np06_owner_deadline(&f.session,f.t,150U)==NP06_QUARANTINED);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_QUARANTINED);
    CHECK(np07_note_barrier(&f.proof,f.t,true)==NP07_BLOCKED);
}
static void p25(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f); barrier_host(&f);
    CHECK(np07_fault(&f.proof,f.t)==NP07_QUARANTINED);
    quarantine(&f);
}
static void p26(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f);
    CHECK(np07_sdk_callback_barrier(&f.proof,f.t)==NP06_PROBE_PENDING);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
}
static void p27(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unreg_rc=ESP_FAIL;
    CHECK(np07_sdk_unregister(&f.proof,f.t,
          "NP07_TEST_BASE",7,&unreg_object)==NP07_QUARANTINED);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_QUARANTINED);
    unreg_rc=ESP_OK;
}
static void p28(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unsigned previous=unregs;
    CHECK(np07_sdk_unregister(&f.proof,f.t,NULL,7,&unreg_object)==NP07_INVALID);
    CHECK(np07_sdk_unregister(&f.proof,f.t,"BASE",7,NULL)==NP07_INVALID);
    tp_ticket bad=f.t; ++bad.owner_id;
    CHECK(np07_sdk_unregister(&f.proof,bad,"BASE",7,&unreg_object)==NP07_STALE);
    CHECK(unregs==previous);
}
static void p29(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    CHECK(np07_sdk_callback_barrier(NULL,f.t)==NP06_PROBE_PENDING);
    CHECK(np07_sdk_callback_barrier(&f.proof,f.t)==NP06_PROBE_PENDING);
}
typedef struct {
    np06_session *session;
    tp_ticket t;
    atomic_bool fire;
    atomic_bool stopped;
    atomic_uint accepted_after;
    atomic_uint accepted, rejected;
} concurrency;
static void *callbacks_worker(void *arg) {
    concurrency *c=arg;
    while(!atomic_load(&c->fire)) sched_yield();
    for(unsigned n=0;n<4000U;n++) {
        bool after=atomic_load_explicit(&c->stopped,memory_order_seq_cst);
        np06_result result=np06_callback_enter(c->session,c->t);
        if(result==NP06_OK) {
            if(after) atomic_fetch_add(&c->accepted_after,1U);
            atomic_fetch_add(&c->accepted,1U);
            CHECK(np06_callback_leave(c->session,c->t)==NP06_OK);
        } else if(result==NP06_BLOCKED) atomic_fetch_add(&c->rejected,1U);
        else CHECK(0);
    }
    return NULL;
}
static void p30(void) {
    fixture f; setup(&f); good_http(&f);
    concurrency c={0}; c.session=&f.session; c.t=f.t;
    atomic_init(&c.fire,false); atomic_init(&c.stopped,false);
    atomic_init(&c.accepted,0U); atomic_init(&c.rejected,0U);
    atomic_init(&c.accepted_after,0U);
    pthread_t p[4];
    for(unsigned i=0;i<4;i++)
        CHECK(pthread_create(&p[i],NULL,callbacks_worker,&c)==0);
    atomic_store(&c.fire,true);
    for(unsigned i=0;i<20000;i++) {
        if(atomic_load(&c.accepted)>=40U) break;
        sched_yield();
    }
    stop(&f);
    atomic_store_explicit(&c.stopped,true,memory_order_seq_cst);
    for(unsigned i=0;i<4;i++) CHECK(pthread_join(p[i],NULL)==0);
    CHECK(atomic_load(&c.accepted_after)==0U);
    CHECK(atomic_load(&c.accepted)+atomic_load(&c.rejected)==16000U);
    CHECK(np06_callback_count(&f.session)==0U);
    unregister_host(&f); barrier_host(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
}
static void p31(void) {
    fixture f; setup(&f); good_http(&f);
    /* Not HTTP: stress only guarded callback references. */
    for(unsigned i=0;i<30000;i++) {
        CHECK(np06_callback_enter(&f.session,f.t)==NP06_OK);
        CHECK(np06_callback_leave(&f.session,f.t)==NP06_OK);
    }
    CHECK(np06_callback_count(&f.session)==0U);
    stop(&f); unregister_host(&f); barrier_host(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
    CHECK(f.http.cleanup_calls==1);
}

/* Security-review supplements, added after frozen ORACLE if useful. */
static void r37(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f);
    unsigned before=unregs;
    CHECK(np07_sdk_unregister(&f.proof,f.t,"BASE",7,&unreg_object)==NP07_BLOCKED);
    CHECK(unregs==before);
}
static void r38(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f);
    CHECK(np07_note_barrier(&f.proof,f.t,false)==NP07_QUARANTINED);
    quarantine(&f);
}
static void r39(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unsigned before=unregs;
    CHECK(np07_sdk_unregister(&f.proof,f.t,NULL,7,&unreg_object)==NP07_INVALID);
    CHECK(unregs==before);
    unregister_host(&f); barrier_host(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
}

/* Independent security review tests AFTER frozen P01-P36 oracle.
 * Evidence deletion is deliberate synthetic fault injection in test only:
 * the production ledger is append-only. */
static void r40_lost_close_proof(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f); barrier_host(&f);
    atomic_fetch_and_explicit(&f.proof.evidence,~NP07_CLOSE_OK,
                              memory_order_seq_cst);
    CHECK(np07_worker_no_refs(&f.proof,f.t)==NP06_PROBE_PENDING);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
}
static void r41_lost_cleanup_proof(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f); barrier_host(&f);
    atomic_fetch_and_explicit(&f.proof.evidence,~NP07_CLEANUP_OK,
                              memory_order_seq_cst);
    CHECK(np07_worker_no_refs(&f.proof,f.t)==NP06_PROBE_PENDING);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
}
static void r42_lost_drain_proof(void) {
    fixture f; setup(&f); good_http(&f); stop(&f);
    unregister_host(&f); barrier_host(&f);
    atomic_fetch_and_explicit(&f.proof.evidence,~NP07_CALLBACKS_DRAINED,
                              memory_order_seq_cst);
    CHECK(np07_callbacks_quiesced(&f.proof,f.t)==NP06_PROBE_PENDING);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
}
typedef struct {
    fixture *f;
    atomic_bool entered;
    atomic_bool allow_leave;
} held_ctx;
static void *held_callback(void *v) {
    held_ctx *ctx=v;
    CHECK(np06_callback_enter(&ctx->f->session,ctx->f->t)==NP06_OK);
    atomic_store_explicit(&ctx->entered,true,memory_order_release);
    while(!atomic_load_explicit(&ctx->allow_leave,memory_order_acquire))
        sched_yield();
    CHECK(np06_callback_leave(&ctx->f->session,ctx->f->t)==NP06_OK);
    return NULL;
}
static void r43_real_overlap_refcount(void) {
    fixture f; setup(&f);
    good_http(&f);
    held_ctx ctx={0}; ctx.f=&f;
    atomic_init(&ctx.entered,false);
    atomic_init(&ctx.allow_leave,false);
    pthread_t thread;
    CHECK(pthread_create(&thread,NULL,held_callback,&ctx)==0);
    while(!atomic_load_explicit(&ctx.entered,memory_order_acquire))
        sched_yield();
    CHECK(np06_callback_count(&f.session)==1U);
    stop(&f);
    unregister_host(&f);
    CHECK(np07_note_barrier(&f.proof,f.t,true)==NP07_WAIT);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_WAIT);
    atomic_store_explicit(&ctx.allow_leave,true,memory_order_release);
    CHECK(pthread_join(thread,NULL)==0);
    CHECK(np06_callback_count(&f.session)==0U);
    barrier_host(&f);
    CHECK(np07_owner_verify(&f.proof,f.t)==NP07_ELIGIBLE);
}
typedef void (*test_case)(void);
int main(void) {
    test_case tests[]={
        p01,p02,p03,p04,p05,p06,p07,p08,p09,p10,p11,
        p12,p13,p14,p15,p16,p17,p18,p19,p20,p21,
        p22,p23,p24,p25,p26,p27,p28,p29,p30,p31
    };
    for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);i++) {
        tests[i]();
        printf("P%02u PASS\n",i+1);
    }
    r37(); puts("R37 PASS");
    r38(); puts("R38 PASS");
    r39(); puts("R39 PASS");
    r40_lost_close_proof(); puts("R40 PASS");
    r41_lost_cleanup_proof(); puts("R41 PASS");
    r42_lost_drain_proof(); puts("R42 PASS");
    r43_real_overlap_refcount(); puts("R43 PASS");
    puts("P01-P31 and review R37-R43 PASS (P32-P36 tool gates separately)");
    return 0;
}
