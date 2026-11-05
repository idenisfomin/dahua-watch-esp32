#include "../executor_evidence.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define CHECK(e) do { if (!(e)) { \
    fprintf(stderr, "%s:%d CHECK FAILED: %s\n", __FILE__, __LINE__, #e); \
    exit(1); \
} } while (0)

typedef struct {
    tp_owner owner;
    np02_gate gate;
} fixture;

static void setup(fixture *f) {
    *f = (fixture){0};
    CHECK(tp_init(&f->owner) == TP_OK);
    CHECK(np02_init(&f->gate, &f->owner) == NP02_OK);
    CHECK(tp_activate(&f->owner, true) == TP_OK);
}
static tp_ticket attach(fixture *f, uint32_t owner_id) {
    tp_ticket ticket = {0};
    CHECK(tp_start(&f->owner, owner_id, true, &ticket) == TP_OK);
    CHECK(np02_attach(&f->gate, ticket) == NP02_OK);
    return ticket;
}
static void evidence(fixture *f, tp_ticket ticket, np02_stage stage,
                     bool pass, tp_outcome outcome, np02_status expected) {
    CHECK(np02_evidence(&f->gate, ticket, stage, pass, outcome) == expected);
}
static void all_evidence(fixture *f, tp_ticket ticket, tp_outcome outcome) {
    evidence(f, ticket, NP02_IO_RETURN, true, outcome, NP02_OK);
    evidence(f, ticket, NP02_CLOSE_OK, true, TP_KNOWN_SUCCESS, NP02_OK);
    evidence(f, ticket, NP02_CLEANUP_OK, true, TP_KNOWN_SUCCESS, NP02_OK);
    evidence(f, ticket, NP02_WORKER_EXITED, true, TP_KNOWN_SUCCESS, NP02_OK);
    evidence(f, ticket, NP02_CALLBACKS_QUIESCED, true, TP_KNOWN_SUCCESS, NP02_OK);
}
static void quarantined(fixture *f, tp_ticket ticket) {
    CHECK(f->owner.state == TP_QUARANTINED);
    CHECK(np02_publish(&f->gate, ticket) == NP02_QUARANTINED);
    CHECK(tp_activate(&f->owner, true) == TP_QUARANTINED_RESULT);
}
static void e01(void) {
    tp_owner o = {0};
    np02_gate g = {0};
    CHECK(tp_init(&o) == TP_OK);
    CHECK(np02_init(&g, &o) == NP02_OK);
    CHECK(g.initialized && g.owner == &o && g.active_count == 0);
}
static void e02(void) {
    fixture f; setup(&f); tp_ticket t = attach(&f, 7);
    CHECK(np02_init(&f.gate, &f.owner) == NP02_BLOCKED);
    CHECK(f.gate.active_count == 1 && tp_can_send(&f.owner, t));
}
static void e03(void) {
    tp_owner o = {0};
    np02_gate g = {0};
    CHECK(np02_init(NULL, &o) == NP02_INVALID);
    CHECK(np02_init(&g, NULL) == NP02_INVALID);
    CHECK(np02_init(&g, &o) == NP02_INVALID);
}
static void e04(void) {
    fixture f; setup(&f);
    const tp_ticket fake = {f.owner.epoch, 77, 42};
    CHECK(np02_attach(&f.gate, fake) == NP02_STALE);
    CHECK(f.gate.active_count == 0);
}
static void e05(void) {
    fixture f; setup(&f);
    const tp_ticket t = attach(&f, 7);
    CHECK(f.gate.active_count == 1 && tp_can_send(&f.owner, t));
}
static void e06(void) {
    fixture f; setup(&f);
    const tp_ticket t = attach(&f, 7);
    CHECK(np02_attach(&f.gate, t) == NP02_REJECT);
    CHECK(f.gate.active_count == 1 && f.owner.active_count == 1);
}
static void e07(void) {
    fixture f; setup(&f);
    tp_ticket tickets[TP_MAX_OPS];
    for (unsigned i=0; i<TP_MAX_OPS; ++i) tickets[i] = attach(&f, i+1);
    tp_ticket ninth = {0};
    CHECK(tp_start(&f.owner, 99, false, &ninth) == TP_BLOCKED);
    CHECK(f.gate.active_count == TP_MAX_OPS);
    for (unsigned i=0; i<TP_MAX_OPS; ++i)
        CHECK(tp_can_send(&f.owner, tickets[i]));
}
static void e08(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    all_evidence(&f,t,TP_KNOWN_SUCCESS);
    CHECK(np02_publish(&f.gate,t) == NP02_PUBLISHED);
    CHECK(f.owner.active_count == 0 && f.gate.active_count == 0);
}
static void e09(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_OK);
    CHECK(np02_publish(&f.gate,t) == NP02_WAIT);
    CHECK(f.owner.active_count == 1 && f.gate.active_count == 1);
}
static void e10(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    tp_ticket other = {0};
    CHECK(f.owner.state == TP_DRAINING);
    CHECK(tp_start(&f.owner,8,false,&other) == TP_BLOCKED);
    CHECK(!tp_can_send(&f.owner,t));
}
static void e11(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7), cancel={0};
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    CHECK(np02_cancel_next(&f.gate,&cancel) == NP02_OK);
    CHECK(cancel.serial == t.serial && cancel.epoch == t.epoch);
    CHECK(np02_cancel_result(&f.gate,cancel,true) == NP02_OK);
    CHECK(np02_publish(&f.gate,t) == NP02_WAIT);
    CHECK(np02_cancel_next(&f.gate,&cancel) == NP02_EMPTY);
    CHECK(tp_activate(&f.owner,true) == TP_BLOCKED);
}
static void e12(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7), cancel={0};
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    CHECK(np02_cancel_next(&f.gate,&cancel) == NP02_OK);
    CHECK(np02_cancel_result(&f.gate,cancel,false) == NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e13(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    all_evidence(&f,t,TP_KNOWN_SUCCESS);
    CHECK(np02_publish(&f.gate,t) == NP02_DROPPED);
    CHECK(f.owner.state == TP_OFFLINE);
    CHECK(tp_activate(&f.owner,true) == TP_OK);
    CHECK(f.owner.epoch == 2);
}
static void e14(void) {
    fixture f; setup(&f); tp_ticket old=attach(&f,7);
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    all_evidence(&f,old,TP_KNOWN_SUCCESS);
    CHECK(np02_publish(&f.gate,old) == NP02_DROPPED);
    CHECK(tp_activate(&f.owner,true) == TP_OK);
    tp_ticket newer=attach(&f,7);
    evidence(&f,old,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_STALE);
    CHECK(tp_can_send(&f.owner,newer) && f.gate.active_count == 1);
}
static void e15(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7), bad=t;
    bad.owner_id=8;
    evidence(&f,bad,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_STALE);
    bad=t; ++bad.serial;
    evidence(&f,bad,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_STALE);
    CHECK(f.owner.state == TP_ONLINE && f.gate.active_count == 1);
}
static void e16(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_AMBIGUOUS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e17(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLOSE_OK,false,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e18(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLOSE_OK,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLEANUP_OK,false,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e19(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLOSE_OK,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLEANUP_OK,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_WORKER_EXITED,false,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e20(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLOSE_OK,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CLEANUP_OK,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_WORKER_EXITED,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_CALLBACKS_QUIESCED,false,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e21(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_CLOSE_OK,true,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e22(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_OK);
    evidence(&f,t,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e23(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    CHECK(np02_deadline(&f.gate,t) == NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e24(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7), bad=t;
    ++bad.serial;
    CHECK(np02_deadline(&f.gate,bad) == NP02_STALE);
    CHECK(f.owner.state == TP_ONLINE && tp_can_send(&f.owner,t));
}
static void e25(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    CHECK(np02_witness_error(&f.gate,t) == NP02_QUARANTINED);
    quarantined(&f,t);
}
static void e26(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    CHECK(np02_deadline(&f.gate,t) == NP02_QUARANTINED);
    CHECK(np02_init(&f.gate,&f.owner) == NP02_BLOCKED);
    CHECK(tp_init(&f.owner) == TP_BLOCKED);
    quarantined(&f,t);
}
static void e27(void) {
    fixture f; setup(&f); tp_ticket unbound={0},cancel={0};
    CHECK(tp_start(&f.owner, 42, false, &unbound) == TP_OK);
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    CHECK(np02_cancel_next(&f.gate,&cancel) == NP02_QUARANTINED);
    CHECK(f.owner.state == TP_QUARANTINED);
}
static void e28(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    evidence(&f,t,NP02_STAGES,true,TP_KNOWN_SUCCESS,NP02_QUARANTINED);
    quarantined(&f,t);
    fixture f2; setup(&f2); tp_ticket t2=attach(&f2,7);
    evidence(&f2,t2,NP02_IO_RETURN,true,(tp_outcome)77,NP02_QUARANTINED);
    quarantined(&f2,t2);
}
static void e29(void) {
    fixture f; setup(&f); tp_ticket t={0};
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    CHECK(f.owner.state == TP_OFFLINE);
    CHECK(np02_cancel_next(&f.gate,&t) == NP02_BLOCKED);
}
static void e30(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    all_evidence(&f,t,TP_KNOWN_NO_EFFECT);
    CHECK(np02_publish(&f.gate,t) == NP02_PUBLISHED);
    CHECK(f.gate.active_count == 0 && f.owner.active_count == 0);
}
static void e31(void) {
    fixture f; setup(&f); tp_ticket old=attach(&f,7);
    all_evidence(&f,old,TP_KNOWN_SUCCESS);
    CHECK(np02_publish(&f.gate,old) == NP02_PUBLISHED);
    tp_ticket newer=attach(&f,7);
    evidence(&f,old,NP02_IO_RETURN,true,TP_KNOWN_SUCCESS,NP02_STALE);
    CHECK(np02_publish(&f.gate,old) == NP02_STALE);
    CHECK(tp_can_send(&f.owner,newer) && f.owner.active_count == 1);
}

/* Post-oracle review additions: global overflow may have no valid ticket. */
static void s33(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7);
    CHECK(np02_global_fault(&f.gate) == NP02_QUARANTINED);
    quarantined(&f,t);
}
static void s34(void) {
    fixture f; setup(&f);
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    CHECK(f.owner.state == TP_OFFLINE);
    CHECK(np02_global_fault(&f.gate) == NP02_QUARANTINED);
    CHECK(tp_activate(&f.owner,true) == TP_QUARANTINED_RESULT);
}
static void s35(void) {
    fixture f; setup(&f); tp_ticket t=attach(&f,7), cancel={0};
    CHECK(np02_wifi_lost(&f.gate) == NP02_OK);
    CHECK(np02_cancel_next(&f.gate,&cancel) == NP02_OK);
    all_evidence(&f,t,TP_KNOWN_SUCCESS);
    CHECK(np02_publish(&f.gate,t) == NP02_DROPPED);
    CHECK(np02_cancel_result(&f.gate,cancel,true) == NP02_STALE);
    CHECK(f.owner.state == TP_OFFLINE);
}

typedef void (*test_fn)(void);
int main(void) {
    const test_fn tests[] = {
        e01,e02,e03,e04,e05,e06,e07,e08,e09,e10,e11,e12,e13,e14,e15,
        e16,e17,e18,e19,e20,e21,e22,e23,e24,e25,e26,e27,e28,e29,e30,e31
    };
    for (unsigned i=0; i<sizeof(tests)/sizeof(tests[0]); ++i) {
        tests[i]();
        printf("E%02u PASS\n", i+1);
    }
    s33(); puts("S33 PASS");
    s34(); puts("S34 PASS");
    s35(); puts("S35 PASS");
    puts("31/31 NP-02 C oracle + 3/3 post-review scenarios PASS (E32 independent)");
    return 0;
}
