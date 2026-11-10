#include "coordinator.h"
#include <stddef.h>

/* This owner is a HOST MODEL ONLY, with a serialized caller contract.
 * It NEVER opens a real ESP-IDF transport gate, Wi-Fi, TLS or socket. */
static bool sync_owner(p4_coord *o, uint64_t now)
{
    if (!o || !o->initialized) return false;

    /* Process P3 clock/lease deadline BEFORE any P2 admission. */
    p3_tick(&o->freshness, now);
    d_tick(&o->drain, now);

    /* A P2 fault invalidates P3 proof, including when cleanup failed. */
    if (o->drain.state == D_BLOCKED)
        p3_hint(&o->freshness, P3_HINT_QUEUE_FAULT, now);

    /* IMPORTANT: missing explicit revoke at P3 lease expiry used to
     * leave P2 OPEN. No public P4 operation bypasses this transition. */
    if (o->freshness.state != P3_PROVEN && o->drain.state == D_OPEN)
        d_revoke(&o->drain, now);

    /* Preserve DRAINING (rather than forcing P2 BLOCKED) on P3 fatal:
     * the owner may still enumerate bounded cancellation intents. */
    return o->freshness.state != P3_QUARANTINED &&
           o->drain.state != D_BLOCKED;
}
void p4_init(p4_coord *o, uint64_t now)
{
    if (!o) return;
    if (o->initialized) {
        /* Never re-arm through a repeated init. The owner may have
         * outstanding operations for which no cleanup was proven. */
        p3_hint(&o->freshness, P3_HINT_QUEUE_FAULT, now);
        d_error(&o->drain);
        return;
    }
    o->initialized = true;
    p3_init(&o->freshness, now);
    d_init(&o->drain);
    (void)sync_owner(o, now);
}
bool p4_begin(p4_coord *o, uint64_t now)
{
    if (!sync_owner(o, now)) return false;
    if (o->drain.active != 0 ||
        (o->drain.state != D_CLOSED && o->drain.state != D_DRAINED))
        return false;
    bool ok=p3_begin_attempt(&o->freshness, now);
    (void)sync_owner(o, now);
    return ok;
}
void p4_hint(p4_coord *o, p3_hint_kind hint, uint64_t now)
{
    if (!o || !o->initialized) return;
    (void)sync_owner(o, now);
    p3_hint(&o->freshness, hint, now);
    (void)sync_owner(o, now);
}
bool p4_probe_start(p4_coord *o, bool associated, bool live_ip,
                    uint64_t now, p3_ticket *out)
{
    if (!sync_owner(o, now)) return false;
    if (o->drain.active != 0 ||
        (o->drain.state != D_CLOSED && o->drain.state != D_DRAINED))
        return false;
    bool ok=p3_probe_start(&o->freshness, associated, live_ip, now, out);
    (void)sync_owner(o, now);
    return ok;
}
bool p4_probe_result(p4_coord *o, p3_ticket ticket,
                     bool proof_ok, bool challenge_ok, uint64_t now)
{
    if (!sync_owner(o, now)) return false;
    if (o->drain.active != 0 ||
        (o->drain.state != D_CLOSED && o->drain.state != D_DRAINED))
        return false;
    if (!p3_probe_result(&o->freshness,ticket,proof_ok,challenge_ok,now)) {
        (void)sync_owner(o, now);
        return false;
    }
    /* External proof flags are NOT trust anchors until an actual
     * authenticated, connection-bound verifier has been implemented. */
    if (!d_open(&o->drain, p3_lease_current(&o->freshness,now),now)) {
        d_error(&o->drain);
        (void)sync_owner(o,now);
        return false;
    }
    (void)sync_owner(o,now);
    return o->drain.state == D_OPEN;
}
bool p4_admit(p4_coord *o, bool associated, bool live_ip,
              uint64_t now, d_ticket *out)
{
    if (!sync_owner(o,now)) return false;
    if (!associated || !live_ip) {
        /* A negative check revokes regardless of missed Wi-Fi events. */
        p3_hint(&o->freshness,associated ? P3_HINT_LOST_IP
                                       : P3_HINT_DISCONNECTED,now);
        (void)sync_owner(o,now);
        return false;
    }
    if (!p3_lease_current(&o->freshness,now)) {
        (void)sync_owner(o,now);
        return false;
    }
    if (o->drain.state!=D_OPEN) return false;
    bool ok=d_admit(&o->drain,out,now);
    (void)sync_owner(o,now);
    return ok && o->drain.state==D_OPEN;
}
bool p4_cancel_next(p4_coord *o,uint64_t now,d_ticket *out)
{
    if (!o || !o->initialized) return false;
    (void)sync_owner(o,now);
    if (o->drain.state!=D_DRAINING) return false;
    bool ok=d_cancel_next(&o->drain,out,now);
    (void)sync_owner(o,now);
    return ok;
}
void p4_complete(p4_coord *o,d_ticket ticket,bool success,uint64_t now)
{
    if (!o || !o->initialized) return;
    (void)sync_owner(o,now);
    d_complete(&o->drain,ticket,success,now);
    (void)sync_owner(o,now);
}
void p4_tick(p4_coord *o,uint64_t now)
{
    (void)sync_owner(o,now);
}
