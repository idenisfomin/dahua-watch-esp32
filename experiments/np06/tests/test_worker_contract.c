#include "../worker_contract.h"
#include "../sdk_worker.h"

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAILED %s:%d: %s\n", __FILE__,__LINE__,#x); exit(1); } } while(0)

typedef struct {
    np06_probe_result worker, callbacks;
    unsigned worker_calls, callback_calls;
} fake_probes;
static np06_probe_result worker_probe(void *context,tp_ticket t) {
    fake_probes *p=context;
    CHECK(t.owner_id!=0); ++p->worker_calls;
    return p->worker;
}
static np06_probe_result callback_probe(void *context,tp_ticket t) {
    fake_probes *p=context;
    CHECK(t.owner_id!=0); ++p->callback_calls;
    return p->callbacks;
}
static np06_probes probes(fake_probes *p) {
    return (np06_probes){worker_probe,callback_probe,p};
}
typedef struct {
    np06_session session;
    tp_ticket ticket;
    fake_probes p;
} fixture;
static void setup(fixture *f) {
    memset(f,0,sizeof(*f));
    f->ticket=(tp_ticket){.epoch=1,.serial=2,.owner_id=3};
    f->p.worker=NP06_PROBE_VERIFIED;
    f->p.callbacks=NP06_PROBE_VERIFIED;
    CHECK(np06_init(&f->session)==NP06_OK);
    CHECK(np06_bind(&f->session,f->ticket,100U,20U)==NP06_OK);
}
static void working(fixture *f) {
    CHECK(np06_worker_begin(&f->session,f->ticket)==NP06_OK);
}
static void parked(fixture *f) {
    working(f);
    CHECK(np06_worker_park(&f->session,f->ticket)==NP06_OK);
}
static void stopped(fixture *f) {
    CHECK(np06_owner_stop(&f->session,f->ticket)==NP06_OK);
}
static void dead(fixture *f) {
    CHECK(np06_get_phase(&f->session)==NP06_DEAD);
    CHECK(np06_owner_verify(&f->session,f->ticket,probes(&f->p))==NP06_QUARANTINED);
}

static void w01(void) {
    np06_session s={0};
    CHECK(np06_init(&s)==NP06_OK);
    CHECK(np06_get_phase(&s)==NP06_EMPTY);
    CHECK(np06_callback_count(&s)==0U);
}
static void w02(void) {
    np06_session s={0}; tp_ticket t={1,2,3};
    CHECK(np06_init(NULL)==NP06_INVALID);
    CHECK(np06_bind(&s,t,10,5)==NP06_INVALID);
    CHECK(np06_worker_begin(&s,t)==NP06_INVALID);
    CHECK(np06_owner_stop(&s,t)==NP06_INVALID);
    CHECK(np06_callback_enter(&s,t)==NP06_INVALID);
    CHECK(np06_owner_verify(&s,t,(np06_probes){0})==NP06_INVALID);
}
static void w03(void) {
    fixture f; setup(&f);
    CHECK(np06_init(&f.session)==NP06_BLOCKED);
    CHECK(np06_get_phase(&f.session)==NP06_BOUND);
}
static void w04(void) {
    fixture f; setup(&f);
    CHECK(f.session.ticket.owner_id==3U);
    CHECK(f.session.deadline_ticks==20U);
    CHECK(np06_get_phase(&f.session)==NP06_BOUND);
}
static void w05(void) {
    np06_session s={0};
    CHECK(np06_init(&s)==NP06_OK);
    CHECK(np06_bind(&s,(tp_ticket){0},1,10)==NP06_INVALID);
    CHECK(np06_bind(&s,(tp_ticket){1,2,3},1,0)==NP06_INVALID);
    CHECK(np06_bind(&s,(tp_ticket){1,2,3},1,UINT32_MAX)==NP06_INVALID);
    CHECK(np06_get_phase(&s)==NP06_EMPTY);
}
static void w06(void) {
    fixture f; setup(&f);
    CHECK(np06_bind(&f.session,(tp_ticket){5,5,5},1,4)==NP06_BLOCKED);
    CHECK(f.session.ticket.epoch==1U);
}
static void w07(void) {
    fixture f; setup(&f);
    working(&f);
    CHECK(np06_get_phase(&f.session)==NP06_ACTIVE);
}
static void w08(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_worker_begin(&f.session,f.ticket)==NP06_REJECT);
    CHECK(np06_get_phase(&f.session)==NP06_ACTIVE);
}
static void w09(void) {
    fixture f; setup(&f); tp_ticket bad=f.ticket; ++bad.serial;
    CHECK(np06_worker_begin(&f.session,bad)==NP06_STALE);
    CHECK(np06_get_phase(&f.session)==NP06_BOUND);
}
static void w10(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_OK);
    CHECK(np06_callback_count(&f.session)==1U);
    CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_OK);
}
static void w11(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_OK);
    CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_OK);
    CHECK(np06_callback_count(&f.session)==0U);
}
static void w12(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_QUARANTINED);
    dead(&f);
}
static void w13(void) {
    fixture f; setup(&f);
    CHECK(np06_worker_park(&f.session,f.ticket)==NP06_QUARANTINED);
    dead(&f);
}
static void w14(void) {
    fixture f; setup(&f); working(&f);
    stopped(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_BLOCKED);
    CHECK(np06_callback_count(&f.session)==0U);
}
static void w15(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_OK);
    stopped(&f);
    CHECK(np06_callback_count(&f.session)==1U);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_BLOCKED);
    CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_OK);
}
static void w16(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_OK);
    CHECK(np06_worker_park(&f.session,f.ticket)==NP06_OK);
    stopped(&f);
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_WAIT);
    CHECK(f.p.worker_calls==0 && f.p.callback_calls==0);
    CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_OK);
}
static void w17(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    f.p.worker=NP06_PROBE_PENDING;
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_WAIT);
    CHECK(f.p.worker_calls==1U && f.p.callback_calls==0U);
}
static void w18(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    f.p.callbacks=NP06_PROBE_PENDING;
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_WAIT);
    CHECK(f.p.worker_calls==1 && f.p.callback_calls==1);
}
static void w19(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_ELIGIBLE);
    CHECK(np06_get_phase(&f.session)==NP06_RELEASE_CANDIDATE);
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_ELIGIBLE);
}
static void w20(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    f.p.worker=NP06_PROBE_FAILED;
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_QUARANTINED);
    dead(&f);
    fixture g; setup(&g); parked(&g); stopped(&g);
    g.p.callbacks=(np06_probe_result)99;
    CHECK(np06_owner_verify(&g.session,g.ticket,probes(&g.p))==NP06_QUARANTINED);
    dead(&g);
}
static void w21(void) {
    fixture f; setup(&f);
    stopped(&f);
    CHECK(np06_worker_begin(&f.session,f.ticket)==NP06_BLOCKED);
    CHECK(np06_get_phase(&f.session)==NP06_BOUND);
}
static void w22(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_owner_deadline(&f.session,f.ticket,119U)==NP06_WAIT);
    CHECK(np06_get_phase(&f.session)==NP06_ACTIVE);
}
static void w23(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_owner_deadline(&f.session,f.ticket,120U)==NP06_QUARANTINED);
    dead(&f);
}
static void w24(void) {
    np06_session s={0}; tp_ticket t={1,2,3};
    CHECK(np06_init(&s)==NP06_OK);
    CHECK(np06_bind(&s,t,UINT32_MAX-3U,5U)==NP06_OK);
    CHECK(np06_owner_deadline(&s,t,0U)==NP06_WAIT);
    CHECK(np06_owner_deadline(&s,t,1U)==NP06_QUARANTINED);
}
static void w25(void) {
    fixture f; setup(&f); working(&f);
    CHECK(np06_owner_deadline(&f.session,f.ticket,120U)==NP06_QUARANTINED);
    CHECK(np06_worker_park(&f.session,f.ticket)==NP06_QUARANTINED);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_QUARANTINED);
    dead(&f);
}
static void w26(void) {
    fixture f; setup(&f); working(&f);
    tp_ticket bad=f.ticket; ++bad.owner_id;
    CHECK(np06_owner_stop(&f.session,bad)==NP06_STALE);
    CHECK(np06_worker_park(&f.session,bad)==NP06_STALE);
    CHECK(np06_callback_leave(&f.session,bad)==NP06_STALE);
    CHECK(np06_get_phase(&f.session)==NP06_ACTIVE);
    CHECK(np06_callback_count(&f.session)==0);
}
static void w27(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_ELIGIBLE);
    CHECK(np06_bind(&f.session,(tp_ticket){2,2,2},1,10)==NP06_BLOCKED);
}
static void w28(void) {
    fixture f; setup(&f); parked(&f);
    CHECK(np06_worker_park(&f.session,f.ticket)==NP06_REJECT);
    CHECK(np06_get_phase(&f.session)==NP06_PARKED);
}
typedef struct {
    np06_session *session;
    tp_ticket ticket;
    atomic_uint accepted;
    atomic_uint rejected;
    atomic_bool start;
    atomic_bool stop_observed;
    atomic_uint accepted_after_stop;
} race_ctx;
static void *racing_callback(void *opaque) {
    race_ctx *c=opaque;
    while(!atomic_load_explicit(&c->start,memory_order_acquire)) sched_yield();
    for(unsigned i=0;i<50000U;i++) {
        const bool past=atomic_load_explicit(&c->stop_observed,memory_order_seq_cst);
        const np06_result result=np06_callback_enter(c->session,c->ticket);
        if(result==NP06_OK) {
            if(past) atomic_fetch_add(&c->accepted_after_stop,1U);
            atomic_fetch_add(&c->accepted,1U);
            CHECK(np06_callback_leave(c->session,c->ticket)==NP06_OK);
        } else if(result==NP06_BLOCKED) atomic_fetch_add(&c->rejected,1U);
        else CHECK(0);
    }
    return NULL;
}
static void w29(void) {
    fixture f; setup(&f); working(&f);
    race_ctx c={0}; c.session=&f.session; c.ticket=f.ticket;
    atomic_init(&c.accepted,0U); atomic_init(&c.rejected,0U);
    atomic_init(&c.accepted_after_stop,0U);
    atomic_init(&c.start,false); atomic_init(&c.stop_observed,false);
    pthread_t p;
    CHECK(pthread_create(&p,NULL,racing_callback,&c)==0);
    atomic_store_explicit(&c.start,true,memory_order_release);
    while(atomic_load(&c.accepted)<100U && atomic_load(&c.rejected)==0U)
        sched_yield();
    stopped(&f);
    atomic_store_explicit(&c.stop_observed,true,memory_order_seq_cst);
    CHECK(pthread_join(p,NULL)==0);
    CHECK(atomic_load(&c.accepted_after_stop)==0U);
    CHECK(np06_callback_count(&f.session)==0U);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_BLOCKED);
}
static void w30(void) {
    fixture f; setup(&f); working(&f);
    for(unsigned i=0;i<30000U;i++) {
        CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_OK);
        CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_OK);
    }
    CHECK(np06_callback_count(&f.session)==0U);
    stopped(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_BLOCKED);
}

/* Real API names but host-local functions: never starts an RTOS. */
static unsigned creates,notifies,works;
static bool create_fail;
static BaseType_t notify_result=pdPASS;
static unsigned stub_task;
static TaskFunction_t saved_fn;
static void *saved_arg;
static uint32_t saved_depth;
TaskHandle_t xTaskCreateStatic(TaskFunction_t fn,const char *name,
    uint32_t depth,void *parameter,UBaseType_t priority,
    StackType_t *stack,StaticTask_t *tcb) {
    CHECK(fn && name && parameter && stack && tcb);
    CHECK(strcmp(name,"np06_lab")==0);
    CHECK(depth==NP06_SDK_STACK_BYTES);
    CHECK(priority==tskIDLE_PRIORITY+1U);
    ++creates; saved_fn=fn; saved_arg=parameter; saved_depth=depth;
    return create_fail ? NULL : &stub_task;
}
BaseType_t xTaskNotifyGive(TaskHandle_t handle) {
    CHECK(handle==&stub_task); ++notifies; return notify_result;
}
uint32_t ulTaskNotifyTake(BaseType_t clear,TickType_t ticks) {
    CHECK(clear==pdTRUE && ticks==portMAX_DELAY);
    return 0U; /* Never invoke looping worker function in this host test. */
}
TickType_t xTaskGetTickCount(void) { return 0xFFFFFAAAU; }
static void dummy_work(void *context) { (void)context; ++works; }
static void w31(void) {
    fixture f; setup(&f); np06_sdk_worker w={0};
    creates=0; notifies=0;
    CHECK(!np06_sdk_worker_create(NULL,&f.session,dummy_work,NULL));
    CHECK(!np06_sdk_worker_create(&w,NULL,dummy_work,NULL));
    CHECK(!np06_sdk_worker_create(&w,&f.session,NULL,NULL));
    CHECK(np06_sdk_worker_create(&w,&f.session,dummy_work,NULL));
    CHECK(creates==1U);
    CHECK(!np06_sdk_worker_create(&w,&f.session,dummy_work,NULL));
    CHECK(creates==1U);
}
static void w32(void) {
    fixture f; setup(&f); np06_sdk_worker w={0};
    creates=0; notifies=0; works=0;
    CHECK(np06_sdk_worker_create(&w,&f.session,dummy_work,NULL));
    CHECK(saved_fn!=NULL && saved_arg==&w && saved_depth==4096U);
    CHECK(np06_sdk_worker_notify(&w));
    CHECK(notifies==1U && works==0U);
    CHECK(np06_sdk_ticks_now()==0xFFFFFAAAU);
    stopped(&f);
    CHECK(!np06_sdk_worker_notify(&w));
}
static void w33(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    CHECK(np06_sdk_task_no_refs(NULL,f.ticket)==NP06_PROBE_PENDING);
    CHECK(np06_sdk_callbacks_unregistered(NULL,f.ticket)==NP06_PROBE_PENDING);
    CHECK(np06_owner_verify(&f.session,f.ticket,
         (np06_probes){np06_sdk_task_no_refs,
                       np06_sdk_callbacks_unregistered,NULL})==NP06_WAIT);
    CHECK(np06_get_phase(&f.session)==NP06_PARKED);
}

/* Post-oracle independent security review supplements. */
static void r38_stop_before_task_create(void) {
    fixture f; setup(&f); np06_sdk_worker worker={0};
    creates=0; create_fail=false;
    stopped(&f);
    CHECK(!np06_sdk_worker_create(&worker,&f.session,dummy_work,NULL));
    CHECK(creates==0U && !worker.created);
    CHECK(!np06_sdk_worker_notify(&worker));
}
static void r39_create_failure_cleanup(void) {
    fixture f; setup(&f); np06_sdk_worker worker={0};
    creates=0; create_fail=true;
    CHECK(!np06_sdk_worker_create(&worker,&f.session,dummy_work,NULL));
    CHECK(!worker.created && worker.handle==NULL && worker.session==NULL);
    create_fail=false;
    CHECK(np06_sdk_worker_create(&worker,&f.session,dummy_work,NULL));
    CHECK(creates==2U && worker.created);
}
static void r40_no_platform_proofs(void) {
    fixture f; setup(&f); parked(&f); stopped(&f);
    CHECK(np06_owner_verify(&f.session,f.ticket,(np06_probes){0})
          ==NP06_INVALID);
    CHECK(np06_get_phase(&f.session)==NP06_PARKED);
    f.p.worker=NP06_PROBE_VERIFIED; f.p.callbacks=NP06_PROBE_VERIFIED;
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_ELIGIBLE);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_BLOCKED);
}
static void r41_callback_started_after_park_before_stop(void) {
    fixture f; setup(&f); parked(&f);
    CHECK(np06_callback_enter(&f.session,f.ticket)==NP06_OK);
    stopped(&f);
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_WAIT);
    CHECK(np06_callback_leave(&f.session,f.ticket)==NP06_OK);
    CHECK(np06_owner_verify(&f.session,f.ticket,probes(&f.p))==NP06_ELIGIBLE);
}
static void r42_idempotent_stop_and_deadline(void) {
    fixture f; setup(&f); working(&f);
    stopped(&f); stopped(&f);
    CHECK(np06_owner_deadline(&f.session,f.ticket,119U)==NP06_WAIT);
    CHECK(np06_owner_deadline(&f.session,f.ticket,120U)==NP06_QUARANTINED);
    dead(&f);
}
typedef void (*testfn)(void);
int main(void) {
    const testfn tests[]={
        w01,w02,w03,w04,w05,w06,w07,w08,w09,w10,w11,
        w12,w13,w14,w15,w16,w17,w18,w19,w20,w21,w22,
        w23,w24,w25,w26,w27,w28,w29,w30,w31,w32,w33
    };
    for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);++i) {
        tests[i]();
        printf("W%02u PASS\n",i+1);
    }
    r38_stop_before_task_create(); puts("R38 PASS");
    r39_create_failure_cleanup(); puts("R39 PASS");
    r40_no_platform_proofs(); puts("R40 PASS");
    r41_callback_started_after_park_before_stop(); puts("R41 PASS");
    r42_idempotent_stop_and_deadline(); puts("R42 PASS");
    puts("W01-W33 and R38-R42 model/mock PASS; W34-W37 external tool gates");
    return 0;
}
