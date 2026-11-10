#include "../loop_owner.h"
#include "../sdk_owned_loop.h"

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n", \
                                  __FILE__,__LINE__,#x);exit(1);} } while(0)

/* SDK API double: a bounded 8-event custom loop with no task.
 * It is deliberately NOT an assertion about actual ESP-IDF runtime. */
typedef struct {
    pthread_mutex_t mutex;
    bool created,registered;
    bool fail_create,fail_register,fail_post,fail_run,fail_unregister,fail_delete;
    bool fail_zero_wait_mutex;
    TickType_t last_post_ticks;
    esp_event_handler_t handler;
    void *handler_ctx;
    esp_event_handler_instance_t instance;
    esp_event_base_t base;
    int32_t id;
    unsigned queued;
    unsigned create_calls,register_calls,post_calls,run_calls,
             unregister_calls,delete_calls,handler_calls,callback_hits;
    bool stop_in_callback;
    np08_sdk_loop *stop_target;
} fake_loop;
static fake_loop q={.mutex=PTHREAD_MUTEX_INITIALIZER};
static int instance_mark;
static atomic_bool delayed_post;
static atomic_bool post_entered;
static atomic_bool release_post;
static const char event_base_name[]="np08.private";
static void reset_sdk(void) {
    atomic_store(&delayed_post,false);
    atomic_store(&post_entered,false);
    atomic_store(&release_post,false);
    pthread_mutex_lock(&q.mutex);
    q.created=q.registered=false;
    q.fail_create=q.fail_register=q.fail_post=q.fail_run=
      q.fail_unregister=q.fail_delete=false;
    q.fail_zero_wait_mutex=false; q.last_post_ticks=0;
    q.handler=NULL;q.handler_ctx=NULL;q.instance=NULL;
    q.base=NULL;q.id=0;q.queued=0;
    q.create_calls=q.register_calls=q.post_calls=q.run_calls=
      q.unregister_calls=q.delete_calls=q.handler_calls=q.callback_hits=0;
    q.stop_in_callback=false;q.stop_target=NULL;
    pthread_mutex_unlock(&q.mutex);
}
esp_err_t esp_event_loop_create(const esp_event_loop_args_t *args,
                                 esp_event_loop_handle_t *out) {
    REQUIRE(args!=NULL && out!=NULL);
    REQUIRE(args->queue_size==NP08_SDK_QUEUE_SIZE);
    REQUIRE(args->task_name==NULL && args->task_stack_size==0);
    pthread_mutex_lock(&q.mutex);
    ++q.create_calls;
    bool fail=q.fail_create;
    if(!fail){q.created=true;*out=&q;}
    pthread_mutex_unlock(&q.mutex);
    return fail?ESP_FAIL:ESP_OK;
}
esp_err_t esp_event_handler_instance_register_with(esp_event_loop_handle_t loop,
    esp_event_base_t base,int32_t id,esp_event_handler_t handler,
    void *arg,esp_event_handler_instance_t *out) {
    REQUIRE(loop==&q && base==event_base_name && id==7);
    REQUIRE(handler!=NULL && arg!=NULL && out!=NULL);
    pthread_mutex_lock(&q.mutex);
    ++q.register_calls;
    bool fail=q.fail_register;
    if(!fail) {
        q.registered=true;q.handler=handler;q.handler_ctx=arg;
        q.base=base;q.id=id;q.instance=&instance_mark;
        *out=&instance_mark;
    }
    pthread_mutex_unlock(&q.mutex);
    return fail?ESP_FAIL:ESP_OK;
}
esp_err_t esp_event_post_to(esp_event_loop_handle_t loop,esp_event_base_t base,
    int32_t id,const void *data,unsigned size,TickType_t ticks) {
    REQUIRE(loop==&q && base==event_base_name && id==7);
    REQUIRE(data==NULL && size==0 && ticks<=NP08_SDK_POST_MAX_WAIT_TICKS);
    if(atomic_load_explicit(&delayed_post,memory_order_acquire)) {
        atomic_store_explicit(&post_entered,true,memory_order_release);
        while(!atomic_load_explicit(&release_post,memory_order_acquire))
            sched_yield();
    }
    pthread_mutex_lock(&q.mutex);
    ++q.post_calls;
    q.last_post_ticks=ticks;
    bool fail=q.fail_post || (q.fail_zero_wait_mutex && ticks==0) ||
              q.queued>=NP08_SDK_QUEUE_SIZE || !q.created;
    if(!fail) ++q.queued;
    pthread_mutex_unlock(&q.mutex);
    return fail?ESP_FAIL:ESP_OK;
}
esp_err_t esp_event_loop_run(esp_event_loop_handle_t loop,TickType_t ticks) {
    REQUIRE(loop==&q && ticks==0);
    pthread_mutex_lock(&q.mutex);
    ++q.run_calls;
    bool fail=q.fail_run;
    unsigned queued=q.queued;
    q.queued=0;
    esp_event_handler_t cb=q.handler;
    void *ctx=q.handler_ctx;
    const bool registered=q.registered;
    esp_event_base_t base=q.base;
    int32_t id=q.id;
    pthread_mutex_unlock(&q.mutex);
    if(fail) return ESP_FAIL;
    for(unsigned i=0;i<queued;i++) {
        if(registered) {
            pthread_mutex_lock(&q.mutex);
            ++q.handler_calls;
            pthread_mutex_unlock(&q.mutex);
            cb(ctx,base,id,NULL);
        }
    }
    return ESP_OK;
}
esp_err_t esp_event_handler_instance_unregister_with(
    esp_event_loop_handle_t loop,esp_event_base_t base,int32_t id,
    esp_event_handler_instance_t instance) {
    REQUIRE(loop==&q && base==event_base_name && id==7);
    REQUIRE(instance==&instance_mark);
    pthread_mutex_lock(&q.mutex);
    ++q.unregister_calls;
    bool fail=q.fail_unregister || !q.registered;
    if(!fail) q.registered=false;
    pthread_mutex_unlock(&q.mutex);
    return fail?ESP_FAIL:ESP_OK;
}
esp_err_t esp_event_loop_delete(esp_event_loop_handle_t loop) {
    REQUIRE(loop==&q);
    pthread_mutex_lock(&q.mutex);
    ++q.delete_calls;
    bool fail=q.fail_delete || !q.created;
    if(!fail) {
        q.created=false; q.registered=false; q.queued=0;
        q.handler=NULL; q.handler_ctx=NULL;
    }
    pthread_mutex_unlock(&q.mutex);
    return fail?ESP_FAIL:ESP_OK;
}

static void callback(void *ctx,int32_t id) {
    REQUIRE(id==7);
    np08_sdk_loop *s=(np08_sdk_loop *)ctx;
    REQUIRE(s!=NULL);
    pthread_mutex_lock(&q.mutex);
    ++q.callback_hits;
    bool should_stop=q.stop_in_callback;
    pthread_mutex_unlock(&q.mutex);
    if(should_stop) REQUIRE(np08_sdk_stop(s)==NP08_OK);
}

typedef struct {
    np06_session worker;
    np08_owner owner;
    np08_sdk_loop sdk;
    tp_ticket ticket;
} fixture;
static void setup_ready(fixture *f) {
    memset(f,0,sizeof(*f));
    reset_sdk();
    f->ticket=(tp_ticket){.epoch=2,.serial=5,.owner_id=7};
    REQUIRE(np06_init(&f->worker)==NP06_OK);
    REQUIRE(np06_bind(&f->worker,f->ticket,100U,500U)==NP06_OK);
    REQUIRE(np08_init(&f->owner,&f->worker,f->ticket)==NP08_OK);
}
static void setup(fixture *f) {
    setup_ready(f);
    REQUIRE(np08_sdk_open(&f->sdk,&f->owner,event_base_name,7,
                          callback,&f->sdk)==NP08_OK);
    REQUIRE(np06_worker_begin(&f->worker,f->ticket)==NP06_OK);
}
static void stop_parked(fixture *f) {
    REQUIRE(np06_worker_park(&f->worker,f->ticket)==NP06_OK);
    REQUIRE(np08_sdk_stop(&f->sdk)==NP08_OK);
}
static void close_success(fixture *f) {
    stop_parked(f);
    REQUIRE(np08_sdk_teardown(&f->sdk)==NP08_RETIRED);
    REQUIRE(np08_get_phase(&f->owner)==NP08_DONE);
}
static void failed(fixture *f) {
    REQUIRE(np08_get_phase(&f->owner)==NP08_FAILED);
    REQUIRE(np08_owner_can_unregister(&f->owner,f->ticket)==NP08_QUARANTINED);
}
static void l01(void) {
    fixture f; setup_ready(&f);
    REQUIRE(np08_get_phase(&f.owner)==NP08_READY);
    REQUIRE(np08_lease_count(&f.owner)==0U);
}
static void l02(void) {
    np08_owner o={0}; np06_session worker={0};
    REQUIRE(np08_init(NULL,&worker,(tp_ticket){0})==NP08_INVALID);
    REQUIRE(np08_init(&o,&worker,(tp_ticket){0})==NP08_INVALID);
    REQUIRE(np08_begin_post(&o,(tp_ticket){1,2,3},NULL)==NP08_INVALID);
}
static void l03(void) {
    fixture f; setup_ready(&f);
    REQUIRE(np08_init(&f.owner,&f.worker,f.ticket)==NP08_BLOCKED);
    REQUIRE(np08_get_phase(&f.owner)==NP08_READY);
}
static void l04(void) {
    fixture f; setup(&f);
    REQUIRE(np08_get_phase(&f.owner)==NP08_REGISTERED);
    REQUIRE(q.create_calls==1U && q.register_calls==1U);
}
static void l05(void) {
    fixture f; setup(&f);
    REQUIRE(np08_owner_dispatch_begin(&f.owner,f.ticket)==NP08_OK);
    REQUIRE(f.owner.dispatching);
    REQUIRE(np08_owner_dispatch_end(&f.owner,f.ticket,true)==NP08_OK);
    REQUIRE(!f.owner.dispatching);
}
static void l06(void) {
    fixture f; setup(&f);
    REQUIRE(np08_owner_dispatch_begin(&f.owner,f.ticket)==NP08_OK);
    REQUIRE(np08_owner_dispatch_begin(&f.owner,f.ticket)==NP08_QUARANTINED);
    failed(&f);
}
static void l07(void) {
    fixture f; setup(&f);
    np08_lease lease={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&lease)==NP08_OK);
    REQUIRE(lease.held && np08_lease_count(&f.owner)==1);
    REQUIRE(np08_end_post(&f.owner,&lease,true)==NP08_OK);
    REQUIRE(np08_lease_count(&f.owner)==0 && !lease.held);
}
static void l08(void) {
    fixture f; setup(&f);
    np08_lease a={0},b={0},c={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&a)==NP08_OK);
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&b)==NP08_OK);
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&c)==NP08_OK);
    REQUIRE(np08_lease_count(&f.owner)==3);
    REQUIRE(np08_end_post(&f.owner,&b,true)==NP08_OK);
    REQUIRE(np08_end_post(&f.owner,&a,true)==NP08_OK);
    REQUIRE(np08_end_post(&f.owner,&c,true)==NP08_OK);
}
static void l09(void) {
    fixture f; setup(&f);
    np08_lease lease={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&lease)==NP08_OK);
    stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    REQUIRE(q.unregister_calls==0 && q.delete_calls==0);
    REQUIRE(np08_end_post(&f.owner,&lease,true)==NP08_OK);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
}
static void l10(void) {
    fixture f; setup(&f); stop_parked(&f);
    np08_lease lease={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&lease)==NP08_BLOCKED);
    REQUIRE(!lease.held && np08_lease_count(&f.owner)==0);
}
static void l11(void) {
    fixture f; setup(&f);
    np08_lease lease={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&lease)==NP08_OK);
    REQUIRE(np08_end_post(&f.owner,&lease,true)==NP08_OK);
    REQUIRE(np08_end_post(&f.owner,&lease,true)==NP08_QUARANTINED);
    failed(&f);
}
static void l12(void) {
    fixture f; setup(&f);
    tp_ticket bad=f.ticket; ++bad.serial;
    np08_lease lease={0};
    REQUIRE(np08_begin_post(&f.owner,bad,&lease)==NP08_STALE);
    REQUIRE(np08_owner_stop(&f.owner,bad)==NP08_STALE);
    REQUIRE(np08_lease_count(&f.owner)==0);
    REQUIRE(np08_get_phase(&f.owner)==NP08_REGISTERED);
}
static void l13(void) {
    fixture f; setup(&f);
    q.fail_run=true;
    REQUIRE(np08_sdk_dispatch(&f.sdk)==NP08_QUARANTINED);
    failed(&f);
}
static void l14(void) {
    fixture f; setup(&f);
    for(unsigned i=0;i<NP08_SDK_QUEUE_SIZE;i++)
        REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_OK);
    REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_QUARANTINED);
    REQUIRE(np08_lease_count(&f.owner)==0);
    failed(&f);
}
static void l15(void) {
    fixture f; setup(&f);
    REQUIRE(np08_owner_dispatch_begin(&f.owner,f.ticket)==NP08_OK);
    stop_parked(&f);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_WAIT);
    REQUIRE(np08_owner_dispatch_end(&f.owner,f.ticket,true)==NP08_OK);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_OK);
}
static void l16(void) {
    fixture f; setup(&f);
    REQUIRE(np08_sdk_stop(&f.sdk)==NP08_OK);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_WAIT);
    REQUIRE(np06_worker_park(&f.worker,f.ticket)==NP06_OK);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_OK);
}
static void l17(void) {
    fixture f; setup(&f);
    REQUIRE(np06_callback_enter(&f.worker,f.ticket)==NP06_OK);
    stop_parked(&f);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_WAIT);
    REQUIRE(np06_callback_leave(&f.worker,f.ticket)==NP06_OK);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_OK);
}
static void l18(void) {
    fixture f; setup(&f); stop_parked(&f);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_OK);
}
static void l19(void) {
    fixture f; setup(&f); stop_parked(&f);
    q.fail_unregister=true;
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_QUARANTINED);
    REQUIRE(q.unregister_calls==1 && q.delete_calls==0);
    failed(&f);
}
static void l20(void) {
    fixture f; setup(&f); stop_parked(&f);
    REQUIRE(np08_owner_unregistered(&f.owner,f.ticket,true)==NP08_OK);
    REQUIRE(np08_get_phase(&f.owner)==NP08_UNREGISTERED);
    REQUIRE(np08_owner_unregistered(&f.owner,f.ticket,true)==NP08_BLOCKED);
}
static void l21(void) {
    fixture f; setup(&f); stop_parked(&f);
    q.fail_delete=true;
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_QUARANTINED);
    REQUIRE(q.unregister_calls==1 && q.delete_calls==1);
    failed(&f);
}
static void l22(void) {
    fixture f; setup(&f); close_success(&f);
    REQUIRE(q.unregister_calls==1 && q.delete_calls==1);
}
static void l23(void) {
    fixture f; setup(&f); close_success(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_INVALID);
    REQUIRE(np08_owner_retire(&f.owner,f.ticket,true)==NP08_BLOCKED);
    REQUIRE(q.unregister_calls==1 && q.delete_calls==1);
}
static void l24(void) {
    fixture f; setup(&f); close_success(&f);
    REQUIRE(np08_init(&f.owner,&f.worker,f.ticket)==NP08_BLOCKED);
    REQUIRE(np08_owner_registered(&f.owner,f.ticket,true)==NP08_BLOCKED);
}
static void l25(void) {
    fixture f; setup(&f);
    REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_OK);
    REQUIRE(np08_sdk_dispatch(&f.sdk)==NP08_OK);
    REQUIRE(q.callback_hits==1U);
    REQUIRE(np08_sdk_stop(&f.sdk)==NP08_OK);
    /* Direct synthetic callback invocation after STOP; trampoline MUST
     * refuse it before invoking operation callback. */
    q.handler(q.handler_ctx,q.base,q.id,NULL);
    REQUIRE(q.callback_hits==1U);
}
static void l26(void) {
    fixture f; setup(&f);
    REQUIRE(q.create_calls==1U);
    REQUIRE(f.sdk.handle==&q);
}
static void l27(void) {
    fixture f; setup(&f);
    REQUIRE(q.instance==&instance_mark);
    REQUIRE(q.base==event_base_name && q.id==7);
}
static void l28(void) {
    fixture f; setup(&f);
    q.fail_post=true;
    REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_QUARANTINED);
    REQUIRE(q.post_calls==1U && np08_lease_count(&f.owner)==0U);
    failed(&f);
}
static void l29(void) {
    fixture f; setup(&f); stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
    REQUIRE(q.unregister_calls==1U);
}
static void l30(void) {
    fixture f; setup(&f);
    np08_lease held={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&held)==NP08_OK);
    stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    REQUIRE(q.delete_calls==0U);
    REQUIRE(np08_end_post(&f.owner,&held,true)==NP08_OK);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
}
static void l31(void) {
    fixture f; setup(&f);
    REQUIRE(np08_sdk_runtime_witness(NULL,f.ticket)==NP06_PROBE_PENDING);
    REQUIRE(np08_sdk_runtime_witness(&f.sdk,f.ticket)==NP06_PROBE_PENDING);
}
typedef struct {
    np08_owner *owner;
    tp_ticket ticket;
    atomic_bool start;
    atomic_uint accepted,blocked,errors,late_accepted;
    atomic_bool stop_complete;
} race;
static void *race_producer(void *arg) {
    race *r=arg;
    while(!atomic_load_explicit(&r->start,memory_order_acquire)) sched_yield();
    for(unsigned n=0;n<8000;n++) {
        const bool after=atomic_load_explicit(&r->stop_complete,memory_order_seq_cst);
        np08_lease lease={0};
        np08_status status=np08_begin_post(r->owner,r->ticket,&lease);
        if(status==NP08_OK || status==NP08_WAIT) {
            if(after && status==NP08_OK) atomic_fetch_add(&r->late_accepted,1U);
            if(lease.held && np08_end_post(r->owner,&lease,true)!=NP08_OK)
                atomic_fetch_add(&r->errors,1U);
            atomic_fetch_add(&r->accepted,1U);
        } else if(status==NP08_BLOCKED) atomic_fetch_add(&r->blocked,1U);
        else atomic_fetch_add(&r->errors,1U);
    }
    return NULL;
}
static void l32(void) {
    fixture f; setup(&f);
    race ctx={0}; ctx.owner=&f.owner;ctx.ticket=f.ticket;
    atomic_init(&ctx.start,false);
    atomic_init(&ctx.stop_complete,false);
    atomic_init(&ctx.accepted,0U);atomic_init(&ctx.blocked,0U);
    atomic_init(&ctx.errors,0U);atomic_init(&ctx.late_accepted,0U);
    pthread_t threads[4];
    for(unsigned i=0;i<4;i++)
        REQUIRE(pthread_create(&threads[i],NULL,race_producer,&ctx)==0);
    atomic_store_explicit(&ctx.start,true,memory_order_release);
    for(unsigned n=0;n<10000 && atomic_load(&ctx.accepted)<20;n++) sched_yield();
    stop_parked(&f);
    atomic_store_explicit(&ctx.stop_complete,true,memory_order_seq_cst);
    for(unsigned i=0;i<4;i++) REQUIRE(pthread_join(threads[i],NULL)==0);
    REQUIRE(atomic_load(&ctx.errors)==0U);
    REQUIRE(atomic_load(&ctx.late_accepted)==0U);
    REQUIRE(atomic_load(&ctx.accepted)+atomic_load(&ctx.blocked)==32000U);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
}
static void l33(void) {
    fixture f; setup(&f);
    np08_lease hold={0};
    REQUIRE(np08_begin_post(&f.owner,f.ticket,&hold)==NP08_OK);
    stop_parked(&f);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_WAIT);
    REQUIRE(np08_end_post(&f.owner,&hold,true)==NP08_OK);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_OK);
}
static void l34(void) {
    fixture f; setup_ready(&f);
    q.fail_create=true;
    REQUIRE(np08_sdk_open(&f.sdk,&f.owner,event_base_name,7,
                          callback,&f.sdk)==NP08_QUARANTINED);
    REQUIRE(q.create_calls==1 && q.register_calls==0);
    failed(&f);
    fixture g; setup_ready(&g);
    q.fail_register=true;
    REQUIRE(np08_sdk_open(&g.sdk,&g.owner,event_base_name,7,
                          callback,&g.sdk)==NP08_QUARANTINED);
    REQUIRE(q.create_calls==1 && q.register_calls==1);
    REQUIRE(q.delete_calls==1);
    failed(&g);
    fixture h; setup(&h);
    q.fail_post=true;
    REQUIRE(np08_sdk_post(&h.sdk,h.ticket)==NP08_QUARANTINED);
    failed(&h);
}

/* Post-oracle independent safety review. No original L test changed. */
static void r40_self_stop_during_dispatch(void) {
    fixture f; setup(&f);
    q.stop_in_callback=true;
    REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_OK);
    REQUIRE(np08_sdk_dispatch(&f.sdk)==NP08_OK);
    REQUIRE(q.callback_hits==1U);
    REQUIRE(np08_get_phase(&f.owner)==NP08_STOPPED);
    REQUIRE(np08_lease_count(&f.owner)==0);
    REQUIRE(np08_owner_can_unregister(&f.owner,f.ticket)==NP08_WAIT);
    REQUIRE(np06_worker_park(&f.worker,f.ticket)==NP06_OK);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
}
typedef struct {fixture *f; np08_status result;} delayed_ctx;
static void *blocked_post(void *arg) {
    delayed_ctx *c=arg;
    c->result=np08_sdk_post(&c->f->sdk,c->f->ticket);
    return NULL;
}
static void r41_inflight_sdk_post_stop(void) {
    fixture f; setup(&f);
    atomic_store(&delayed_post,true);
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    pthread_t thread;
    REQUIRE(pthread_create(&thread,NULL,blocked_post,&c)==0);
    while(!atomic_load_explicit(&post_entered,memory_order_acquire))
        sched_yield();
    REQUIRE(np08_lease_count(&f.owner)==1U);
    stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    REQUIRE(q.delete_calls==0U && q.unregister_calls==0U);
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(thread,NULL)==0);
    REQUIRE(c.result==NP08_OK);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
}
static void r42_after_retire_no_unsafe_handle_read(void) {
    fixture f; setup(&f); close_success(&f);
    const unsigned previous=q.post_calls;
    REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_BLOCKED);
    REQUIRE(q.post_calls==previous);
    REQUIRE(np08_get_phase(&f.owner)==NP08_DONE);
}
static void r43_bad_event_base_no_callback(void) {
    fixture f; setup(&f);
    q.handler(q.handler_ctx,"INJECT_BAD_BASE",7,NULL);
    failed(&f);
    REQUIRE(q.callback_hits==0U);
}
static void r44_failed_post_concurrent_with_stop(void) {
    fixture f; setup(&f);
    atomic_store(&delayed_post,true);
    q.fail_post=true;
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    pthread_t thread;
    REQUIRE(pthread_create(&thread,NULL,blocked_post,&c)==0);
    while(!atomic_load_explicit(&post_entered,memory_order_acquire))
        sched_yield();
    REQUIRE(np08_lease_count(&f.owner)==1U);
    stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(thread,NULL)==0);
    REQUIRE(c.result==NP08_QUARANTINED);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_QUARANTINED);
    REQUIRE(q.unregister_calls==0U && q.delete_calls==0U);
    failed(&f);
}
/* Post-H04 independent tests of bounded SDK mutex/queue wait contract. */
static void r45_bounded_wait_survives_fake_zero_wait_contention(void) {
    fixture f; setup(&f);
    q.fail_zero_wait_mutex=true;
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,10U)==NP08_OK);
    REQUIRE(q.last_post_ticks==10U && q.post_calls==1U);
    REQUIRE(np08_sdk_dispatch(&f.sdk)==NP08_OK);
    REQUIRE(q.callback_hits==1U);
    close_success(&f);
}
static void r46_original_nonblocking_still_fails_closed(void) {
    fixture f; setup(&f);
    q.fail_zero_wait_mutex=true;
    REQUIRE(np08_sdk_post(&f.sdk,f.ticket)==NP08_QUARANTINED);
    REQUIRE(q.last_post_ticks==0U && q.post_calls==1U);
    REQUIRE(q.unregister_calls==0U && q.delete_calls==0U);
    failed(&f);
}
static void r47_bounded_out_of_range_no_sdk_or_lease(void) {
    fixture f; setup(&f);
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,11U)==NP08_INVALID);
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,(TickType_t)-1)
            ==NP08_INVALID);
    REQUIRE(q.post_calls==0U && np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_get_phase(&f.owner)==NP08_REGISTERED);
    close_success(&f);
}
static void r48_bounded_real_sdk_failure_still_quarantines(void) {
    fixture f; setup(&f);
    q.fail_post=true;
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,10U)==NP08_QUARANTINED);
    REQUIRE(q.last_post_ticks==10U);
    REQUIRE(q.unregister_calls==0U && q.delete_calls==0U);
    failed(&f);
}
static void r49_bounded_after_retire_never_reads_handle(void) {
    fixture f; setup(&f); close_success(&f);
    const unsigned calls=q.post_calls;
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,10U)==NP08_BLOCKED);
    REQUIRE(q.post_calls==calls);
    REQUIRE(np08_get_phase(&f.owner)==NP08_DONE);
}
static void *blocked_post_bounded(void *arg) {
    delayed_ctx *c=arg;
    c->result=np08_sdk_post_bounded(&c->f->sdk,c->f->ticket,10U);
    return NULL;
}
static void r50_bounded_sdk_lease_blocks_teardown_until_release(void) {
    fixture f; setup(&f);
    atomic_store(&delayed_post,true);
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    pthread_t thread;
    REQUIRE(pthread_create(&thread,NULL,blocked_post_bounded,&c)==0);
    while(!atomic_load_explicit(&post_entered,memory_order_acquire))
        sched_yield();
    REQUIRE(np08_lease_count(&f.owner)==1U);
    stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    REQUIRE(q.unregister_calls==0U && q.delete_calls==0U);
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(thread,NULL)==0);
    REQUIRE(c.result==NP08_OK && q.last_post_ticks==10U);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
}
/* Additional negative SDK ownership event-loop injection tests. */
typedef void (*test_case)(void);
int main(void) {
    const test_case tests[]={
        l01,l02,l03,l04,l05,l06,l07,l08,l09,l10,l11,l12,
        l13,l14,l15,l16,l17,l18,l19,l20,l21,l22,l23,l24,
        l25,l26,l27,l28,l29,l30,l31,l32,l33,l34
    };
    for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);++i) {
        tests[i]();printf("L%02u PASS\n",i+1);
    }
    r40_self_stop_during_dispatch(); puts("R40 PASS");
    r41_inflight_sdk_post_stop(); puts("R41 PASS");
    r42_after_retire_no_unsafe_handle_read(); puts("R42 PASS");
    r43_bad_event_base_no_callback(); puts("R43 PASS");
    r44_failed_post_concurrent_with_stop(); puts("R44 PASS");
    r45_bounded_wait_survives_fake_zero_wait_contention(); puts("R45 PASS");
    r46_original_nonblocking_still_fails_closed(); puts("R46 PASS");
    r47_bounded_out_of_range_no_sdk_or_lease(); puts("R47 PASS");
    r48_bounded_real_sdk_failure_still_quarantines(); puts("R48 PASS");
    r49_bounded_after_retire_never_reads_handle(); puts("R49 PASS");
    r50_bounded_sdk_lease_blocks_teardown_until_release(); puts("R50 PASS");
    puts("L01-L34, R40-R50 PASS (L35-L39 independent tool gates)");
    return 0;
}
