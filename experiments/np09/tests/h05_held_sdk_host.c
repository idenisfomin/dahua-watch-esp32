/* NP09/H05 independent-on-paper host gate.
 * Reuses the proven NP08 SDK fake as a fixture, but exercises newly
 * frozen H05 ordering expectations with bounded observation deadlines.
 *
 * NOT a real FreeRTOS SDK HIL test: this trap is inside fake
 * esp_event_post_to, not Espressif's runtime implementation.
 */
#define _POSIX_C_SOURCE 200809L
#define main np08_original_host_main
#include "../../np08/tests/test_owned_loop.c"
#undef main

#include <time.h>
#include <stdint.h>

static uint64_t h05_clock_ms(void) {
    struct timespec now;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC,&now)==0);
    return (uint64_t)now.tv_sec*1000U+(uint64_t)now.tv_nsec/1000000U;
}
static bool h05_await(atomic_bool *flag,unsigned timeout_ms) {
    const uint64_t until=h05_clock_ms()+timeout_ms;
    while(!atomic_load_explicit(flag,memory_order_acquire)) {
        if(h05_clock_ms()>=until) return false;
        sched_yield();
    }
    return true;
}
static void h05_assert_no_cleanup(void) {
    pthread_mutex_lock(&q.mutex);
    REQUIRE(q.unregister_calls==0U && q.delete_calls==0U);
    pthread_mutex_unlock(&q.mutex);
}
static void h05_success(void) {
    fixture f;setup(&f);
    atomic_store(&delayed_post,true);
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    pthread_t thread;
    REQUIRE(pthread_create(&thread,NULL,blocked_post_bounded,&c)==0);
    if(!h05_await(&post_entered,2000U)) {
        atomic_store(&release_post,true);
        REQUIRE(pthread_join(thread,NULL)==0);
        REQUIRE(false && "SDK entry deadline exceeded");
    }
    REQUIRE(np08_lease_count(&f.owner)==1U);
    REQUIRE(np08_get_phase(&f.owner)==NP08_REGISTERED);
    stop_parked(&f);
    REQUIRE(np08_get_phase(&f.owner)==NP08_STOPPED);
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,10U)==NP08_BLOCKED);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    h05_assert_no_cleanup();
    for(unsigned n=0;n<10;n++) {
        REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
        REQUIRE(np08_lease_count(&f.owner)==1U);
        h05_assert_no_cleanup();
    }
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(thread,NULL)==0);
    REQUIRE(c.result==NP08_OK);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(q.post_calls==1U && q.last_post_ticks==10U);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_RETIRED);
    REQUIRE(q.unregister_calls==1U && q.delete_calls==1U);
    REQUIRE(np08_sdk_post_bounded(&f.sdk,f.ticket,10U)==NP08_BLOCKED);
    puts("H05-01..07/12: HELD_SUCCESS_STOP_WAIT_RELEASE_RETIRE_PASS");
}
static void h05_sdk_error(void) {
    fixture f;setup(&f);
    atomic_store(&delayed_post,true);
    q.fail_post=true;
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    pthread_t thread;
    REQUIRE(pthread_create(&thread,NULL,blocked_post_bounded,&c)==0);
    if(!h05_await(&post_entered,2000U)) {
        atomic_store(&release_post,true);
        REQUIRE(pthread_join(thread,NULL)==0);
        REQUIRE(false && "SDK entry deadline exceeded");
    }
    REQUIRE(np08_lease_count(&f.owner)==1U);
    stop_parked(&f);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
    h05_assert_no_cleanup();
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(thread,NULL)==0);
    REQUIRE(c.result==NP08_QUARANTINED);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_get_phase(&f.owner)==NP08_FAILED);
    REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_QUARANTINED);
    h05_assert_no_cleanup();
    puts("H05-08..09/14: HELD_SDK_FAILURE_QUARANTINED_PASS");
}
static void h05_timeout_no_unreg(void) {
    fixture f;setup(&f);
    atomic_store(&delayed_post,true);
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    pthread_t thread;
    REQUIRE(pthread_create(&thread,NULL,blocked_post_bounded,&c)==0);
    if(!h05_await(&post_entered,2000U)) {
        atomic_store(&release_post,true);
        REQUIRE(pthread_join(thread,NULL)==0);
        REQUIRE(false && "SDK entry deadline exceeded");
    }
    REQUIRE(np08_lease_count(&f.owner)==1U);
    stop_parked(&f);
    const uint64_t start=h05_clock_ms();
    while(h05_clock_ms()-start<40U) {
        REQUIRE(np08_sdk_teardown(&f.sdk)==NP08_WAIT);
        h05_assert_no_cleanup();
        sched_yield();
    }
    /* This is an expected fail-closed timeout state, not a normal
     * successful retirement or production recovery. The harness alone
     * releases its fake SDK trap to join the pthread and avoid UAF. */
    REQUIRE(np08_lease_count(&f.owner)==1U);
    h05_assert_no_cleanup();
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(thread,NULL)==0);
    REQUIRE(c.result==NP08_OK);
    REQUIRE(q.unregister_calls==0U && q.delete_calls==0U);
    puts("H05-11: LEASE_TIMEOUT_FAIL_CLOSED_NO_CLEANUP_PASS");
}
typedef struct {
    fixture *f;
    atomic_bool allow_entry;
    np08_status result;
} h05_not_entered_ctx;
static void *h05_gated_producer(void *arg) {
    h05_not_entered_ctx *const c=(h05_not_entered_ctx *)arg;
    while(!atomic_load_explicit(&c->allow_entry,memory_order_acquire))
        sched_yield();
    c->result=np08_sdk_post_bounded(&c->f->sdk,c->f->ticket,10U);
    return NULL;
}
static void h05_not_entered_before_stop(void) {
    fixture f;setup(&f);
    /* A real pthread is created, but deliberately prevented from
     * entering the SDK; this cannot establish an ENTERED witness. */
    h05_not_entered_ctx ctx={.f=&f,.result=NP08_INVALID};
    atomic_init(&ctx.allow_entry,false);
    pthread_t producer;
    REQUIRE(pthread_create(&producer,NULL,h05_gated_producer,&ctx)==0);
    const uint64_t start=h05_clock_ms();
    while(h05_clock_ms()-start<20U) sched_yield();
    REQUIRE(!atomic_load_explicit(&post_entered,memory_order_acquire));
    REQUIRE(np08_lease_count(&f.owner)==0U);
    stop_parked(&f);
    h05_assert_no_cleanup();
    atomic_store_explicit(&ctx.allow_entry,true,memory_order_release);
    REQUIRE(pthread_join(producer,NULL)==0);
    REQUIRE(ctx.result==NP08_BLOCKED);
    REQUIRE(q.post_calls==0U);
    h05_assert_no_cleanup();
    /* No teardown: fail-closed owner path for missing ENTERED witness. */
    puts("H05-10: NO_ENTERED_WITNESS_REJECTED_PASS");
}
#ifdef NP08_H05_PHASE_RACE_TEST
/* Called ONLY from instrumented /tmp copy of owner_can_unregister,
 * after the first phase reads but before the owner samples leases.
 * Joining guarantees SDK failure and its lease decrement occurred.
 * Never compile this instrumentation in a device build. */
static pthread_t h05_race_thread;
static atomic_bool h05_race_hook_armed;
static atomic_bool h05_race_hook_joined;
void np08_test_before_lease_sample(void) {
    if(!atomic_exchange_explicit(&h05_race_hook_armed,false,
                                 memory_order_acq_rel))
        return;
    atomic_store_explicit(&release_post,true,memory_order_release);
    REQUIRE(pthread_join(h05_race_thread,NULL)==0);
    atomic_store_explicit(&h05_race_hook_joined,true,memory_order_release);
}
static void h05_phase_fault_after_first_check(void) {
    fixture f;setup(&f);
    q.fail_post=true;
    atomic_store_explicit(&delayed_post,true,memory_order_release);
    delayed_ctx c={.f=&f,.result=NP08_INVALID};
    atomic_init(&h05_race_hook_armed,false);
    atomic_init(&h05_race_hook_joined,false);
    REQUIRE(pthread_create(&h05_race_thread,NULL,
                           blocked_post_bounded,&c)==0);
    if(!h05_await(&post_entered,2000U)) {
        atomic_store_explicit(&release_post,true,memory_order_release);
        REQUIRE(pthread_join(h05_race_thread,NULL)==0);
        REQUIRE(false && "SDK entry deadline exceeded");
    }
    REQUIRE(np08_lease_count(&f.owner)==1U);
    stop_parked(&f);
    atomic_store_explicit(&h05_race_hook_armed,true,memory_order_release);
    const np08_status status=np08_sdk_teardown(&f.sdk);
    REQUIRE(atomic_load_explicit(&h05_race_hook_joined,
                                 memory_order_acquire));
    REQUIRE(status==NP08_QUARANTINED);
    REQUIRE(c.result==NP08_QUARANTINED);
    REQUIRE(np08_lease_count(&f.owner)==0U);
    REQUIRE(np08_get_phase(&f.owner)==NP08_FAILED);
    h05_assert_no_cleanup();
    puts("H05-RACE: ERROR_PUBLISHED_BEFORE_ZERO_LEASES_NO_UNREGISTER_PASS");
}
#endif

int main(int argc,char **argv) {
    /* Optional targeted run is reserved for the independent mutation
     * control, so a broken NP08 model cannot be caught by legacy tests
     * before H05's own held-lease gate has been exercised. */
#ifdef NP08_H05_PHASE_RACE_TEST
    if(argc==2 && strcmp(argv[1],"--phase-race")==0) {
        h05_phase_fault_after_first_check();
        return 0;
    }
#endif
    if(argc==1) {
        REQUIRE(np08_original_host_main()==0);
    } else {
        REQUIRE(argc==2 && strcmp(argv[1],"--h05-only")==0);
    }
    h05_success();
    h05_sdk_error();
    h05_timeout_no_unreg();
    h05_not_entered_before_stop();
    puts("NP09_H05_HOST_ORACLE_PASS (NOT_HIL_VERIFIED)");
    return 0;
}
