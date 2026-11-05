#include "../transport_owner.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    exit(1); \
} } while (0)

static tp_owner online(void) {
    tp_owner o = {0};
    CHECK(tp_init(&o) == TP_OK);
    CHECK(tp_activate(&o, true) == TP_OK);
    return o;
}
static tp_ticket begin(tp_owner *o, uint32_t id) {
    tp_ticket t = {0};
    CHECK(tp_start(o, id, false, &t) == TP_OK);
    return t;
}
static void drain_one(tp_owner *o, tp_ticket t) {
    CHECK(tp_wifi_lost(o) == TP_OK);
    CHECK(tp_finish(o, t, TP_KNOWN_SUCCESS, true) == TP_DROPPED);
    CHECK(o->state == TP_OFFLINE && o->active_count == 0);
}
static void n01(void) {
    tp_owner o = {0}; CHECK(tp_init(&o) == TP_OK);
    CHECK(o.initialized && o.state == TP_OFFLINE);
    CHECK(o.epoch == 0 && o.active_count == 0);
}
static void n02(void) {
    tp_owner o = {0}; CHECK(tp_init(&o) == TP_OK); tp_ticket t = {0};
    CHECK(tp_start(&o, 7, false, &t) == TP_BLOCKED);
    CHECK(o.active_count == 0);
}
static void n03(void) {
    tp_owner o = {0}; CHECK(tp_init(&o) == TP_OK);
    CHECK(tp_activate(&o, false) == TP_BLOCKED);
    CHECK(o.epoch == 0 && o.state == TP_OFFLINE);
}
static void n04(void) {
    tp_owner o = online();
    CHECK(o.epoch == 1 && o.state == TP_ONLINE);
}
static void n05(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(t.epoch == 1 && t.serial != 0 && t.owner_id == 7);
    CHECK(o.active_count == 1 && tp_can_send(&o, t));
}
static void n06(void) {
    tp_owner o = online(); tp_ticket t[TP_MAX_OPS];
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) t[i] = begin(&o, i + 1);
    tp_ticket bad = {0};
    CHECK(tp_start(&o, 7, false, &bad) == TP_BLOCKED);
    CHECK(o.active_count == TP_MAX_OPS);
    for (unsigned i = 0; i < TP_MAX_OPS; ++i)
        CHECK(tp_finish(&o, t[i], TP_KNOWN_SUCCESS, true) == TP_ACCEPTED);
    CHECK(o.active_count == 0);
}
static void n07(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(o.state == TP_DRAINING && !tp_can_send(&o, t));
    tp_ticket out = {0}; CHECK(tp_start(&o, 2, false, &out) == TP_BLOCKED);
}
static void n08(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7), cancel = {0};
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(tp_take_cancel(&o, &cancel) == TP_OK);
    CHECK(cancel.epoch == t.epoch && cancel.serial == t.serial);
    CHECK(cancel.owner_id == t.owner_id && o.active_count == 1);
    CHECK(tp_take_cancel(&o, &cancel) == TP_EMPTY);
}
static void n09(void) {
    tp_owner o = online(); (void)begin(&o, 7);
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(tp_activate(&o, true) == TP_BLOCKED);
    CHECK(o.epoch == 1 && o.state == TP_DRAINING);
}
static void n10(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    drain_one(&o, t);
}
static void n11(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    drain_one(&o, t);
    CHECK(tp_activate(&o, false) == TP_BLOCKED);
    CHECK(tp_activate(&o, true) == TP_OK);
    CHECK(o.epoch == 2 && o.state == TP_ONLINE);
}
static void n12(void) {
    tp_owner o = online(); tp_ticket old = begin(&o, 7);
    drain_one(&o, old);
    CHECK(tp_activate(&o, true) == TP_OK);
    tp_ticket fresh = begin(&o, 7);
    CHECK(fresh.epoch > old.epoch);
    CHECK(tp_finish(&o, old, TP_KNOWN_SUCCESS, true) == TP_STALE);
    CHECK(o.active_count == 1 && tp_can_send(&o, fresh));
}
static void n13(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7), bad = t;
    bad.owner_id = 8;
    CHECK(tp_finish(&o, bad, TP_KNOWN_SUCCESS, true) == TP_STALE);
    bad = t; ++bad.serial;
    CHECK(tp_finish(&o, bad, TP_KNOWN_SUCCESS, true) == TP_STALE);
    CHECK(o.active_count == 1);
}
static void n14(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_finish(&o, t, TP_KNOWN_SUCCESS, true) == TP_ACCEPTED);
    CHECK(tp_finish(&o, t, TP_KNOWN_SUCCESS, true) == TP_STALE);
    CHECK(o.active_count == 0);
}
static void n15(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_finish(&o, t, TP_KNOWN_SUCCESS, false) == TP_QUARANTINED_RESULT);
    CHECK(o.state == TP_QUARANTINED);
    CHECK(tp_activate(&o, true) == TP_QUARANTINED_RESULT);
}
static void n16(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_finish(&o, t, TP_AMBIGUOUS, true) == TP_QUARANTINED_RESULT);
    CHECK(o.state == TP_QUARANTINED);
}
static void n17(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_timeout(&o, t) == TP_QUARANTINED_RESULT);
    CHECK(o.state == TP_QUARANTINED);
}
static void n18(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7), bad = t;
    ++bad.serial;
    CHECK(tp_timeout(&o, bad) == TP_STALE);
    CHECK(o.state == TP_ONLINE && tp_can_send(&o, t));
}
static void n19(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(tp_cancel_failed(&o, t) == TP_QUARANTINED_RESULT);
    CHECK(o.state == TP_QUARANTINED);
}
static void n20(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_finish(&o, t, TP_KNOWN_SUCCESS, true) == TP_ACCEPTED);
    CHECK(o.state == TP_ONLINE && o.active_count == 0);
    CHECK(!tp_can_send(&o, t));
}
static void n21(void) {
    tp_owner o = online(); tp_ticket t = {0};
    CHECK(tp_start(&o, 7, true, &t) == TP_OK);
    CHECK(tp_finish(&o, t, TP_KNOWN_NO_EFFECT, true) == TP_ACCEPTED);
    CHECK(o.active_count == 0);
}
static void n22(void) {
    tp_owner o = online(); tp_ticket t = {0};
    CHECK(tp_start(&o, 0, false, &t) == TP_INVALID);
    CHECK(tp_start(&o, 1, false, NULL) == TP_INVALID);
    CHECK(o.active_count == 0 && o.serial == 0);
}
static void n23(void) {
    tp_owner o = online(); tp_ticket t = {0};
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(o.state == TP_OFFLINE);
    CHECK(tp_take_cancel(&o, &t) == TP_BLOCKED);
}
static void n24(void) {
    tp_owner o = online(); (void)begin(&o, 7);
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(tp_wifi_lost(&o) == TP_BLOCKED);
    tp_ticket out;
    CHECK(tp_take_cancel(&o, &out) == TP_OK);
    CHECK(tp_take_cancel(&o, &out) == TP_EMPTY);
}
static void n25(void) {
    tp_owner o = {0}; CHECK(tp_init(&o) == TP_OK); o.epoch = UINT64_MAX;
    CHECK(tp_activate(&o, true) == TP_QUARANTINED_RESULT);
    CHECK(o.epoch == UINT64_MAX && o.state == TP_QUARANTINED);
}
static void n26(void) {
    tp_owner o = online(); o.serial = UINT64_MAX;
    tp_ticket t = {0};
    CHECK(tp_start(&o, 7, false, &t) == TP_QUARANTINED_RESULT);
    CHECK(o.serial == UINT64_MAX && o.active_count == 0);
}
static void n27(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    drain_one(&o, t);
    CHECK(tp_activate(&o, true) == TP_OK);
    tp_ticket t2 = begin(&o, 3);
    CHECK(tp_cancel_failed(&o, t) == TP_STALE);
    CHECK(tp_timeout(&o, t) == TP_STALE);
    CHECK(o.state == TP_ONLINE && tp_can_send(&o, t2));
}
static void n28(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_timeout(&o, t) == TP_QUARANTINED_RESULT);
    CHECK(tp_finish(&o, t, TP_KNOWN_SUCCESS, true) == TP_QUARANTINED_RESULT);
    CHECK(o.state == TP_QUARANTINED && o.active_count == 1);
}
static void n29(void) {
    tp_owner o = online(); (void)begin(&o, 7); tp_ticket cancel;
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(tp_take_cancel(&o, &cancel) == TP_OK);
    CHECK(tp_activate(&o, true) == TP_BLOCKED);
    CHECK(o.state == TP_DRAINING && o.active_count == 1);
}

/* Post-oracle security-review additions: never weaken original N01-N29. */
static void s01(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_wifi_lost(&o) == TP_OK);
    CHECK(tp_init(&o) == TP_BLOCKED);
    CHECK(o.state == TP_DRAINING && o.active_count == 1);
    CHECK(tp_finish(&o, t, TP_KNOWN_SUCCESS, true) == TP_DROPPED);
}
static void s02(void) {
    tp_owner o = online(); tp_ticket t = begin(&o, 7);
    CHECK(tp_timeout(&o, t) == TP_QUARANTINED_RESULT);
    CHECK(tp_init(&o) == TP_BLOCKED);
    CHECK(o.state == TP_QUARANTINED);
}
static void s03(void) {
    tp_owner o = {0};
    CHECK(tp_init(&o) == TP_OK);
    CHECK(tp_init(&o) == TP_BLOCKED);
    CHECK(tp_init(NULL) == TP_INVALID);
}

typedef void (*test_fn)(void);
int main(void) {
    const test_fn cases[] = {
        n01,n02,n03,n04,n05,n06,n07,n08,n09,n10,
        n11,n12,n13,n14,n15,n16,n17,n18,n19,n20,
        n21,n22,n23,n24,n25,n26,n27,n28,n29
    };
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        cases[i]();
        printf("N%02u PASS\n", i + 1);
    }
    s01(); puts("S01 PASS");
    s02(); puts("S02 PASS");
    s03(); puts("S03 PASS");
    printf("29/29 predeclared C scenarios + 3/3 review scenarios PASS (N30 in runner)\n");
    return 0;
}
