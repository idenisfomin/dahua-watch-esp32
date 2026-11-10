#include "freshness.h"
#include <limits.h>
#include <stddef.h>

static void quarantine(p3_owner *o)
{
    o->initialized = true;
    o->state = P3_QUARANTINED;
    o->due_ms = 0;
}

/* All APIs run on one serialized owner. Host time is not producer time. */
static bool advance(p3_owner *o, uint64_t now)
{
    if (!o) return false;
    if (!o->initialized || now < o->last_ms ||
        o->state < P3_OFFLINE || o->state > P3_QUARANTINED) {
        quarantine(o);
        return false;
    }
    o->last_ms = now;
    if (o->state == P3_QUARANTINED) return false;
    if ((o->state == P3_CONNECTING || o->state == P3_PROBING ||
         o->state == P3_PROVEN) && now >= o->due_ms) {
        o->state = P3_OFFLINE;
        o->due_ms = 0;
    }
    return true;
}
static bool set_deadline(p3_owner *o, uint64_t now, uint64_t delta)
{
    if (now > UINT64_MAX-delta) {
        quarantine(o);
        return false;
    }
    o->due_ms=now+delta;
    return true;
}
void p3_init(p3_owner *o, uint64_t now)
{
    if (!o) return;
    if (o->initialized) { quarantine(o); return; }
    o->initialized=true;
    o->state=P3_OFFLINE;
    o->last_ms=now;
    o->due_ms=0;
}
bool p3_begin_attempt(p3_owner *o, uint64_t now)
{
    if (!advance(o,now) || o->state!=P3_OFFLINE) return false;
    if (o->epoch==UINT64_MAX) { quarantine(o); return false; }
    if (!set_deadline(o,now,P3_ASSOC_TIMEOUT_MS)) return false;
    ++o->epoch;
    o->state=P3_CONNECTING;
    return true;
}
void p3_hint(p3_owner *o, p3_hint_kind hint, uint64_t now)
{
    if (!advance(o,now)) return;
    switch (hint) {
    case P3_HINT_CONNECTED:
    case P3_HINT_GOT_IP:
        /* Positive events are only wakeup hints; no state changes. */
        break;
    case P3_HINT_DISCONNECTED:
    case P3_HINT_LOST_IP:
        o->state=P3_OFFLINE;
        o->due_ms=0;
        break;
    case P3_HINT_STOPPED:
    case P3_HINT_QUEUE_FAULT:
    default:
        quarantine(o);
        break;
    }
}
bool p3_probe_start(p3_owner *o, bool associated, bool live_ip,
                    uint64_t now, p3_ticket *out)
{
    if (!advance(o,now) || !out || o->state!=P3_CONNECTING ||
        !associated || !live_ip) return false;
    if (o->serial==UINT64_MAX) { quarantine(o); return false; }
    if (!set_deadline(o,now,P3_PROBE_TIMEOUT_MS)) return false;
    ++o->serial;
    *out=(p3_ticket){o->epoch,o->serial};
    o->state=P3_PROBING;
    return true;
}
bool p3_probe_result(p3_owner *o, p3_ticket ticket, bool proof_ok,
                     bool challenge_ok, uint64_t now)
{
    if (!advance(o,now) || o->state!=P3_PROBING ||
        ticket.epoch!=o->epoch || ticket.serial!=o->serial)
        return false;
    if (!proof_ok || !challenge_ok) {
        o->state=P3_OFFLINE;
        o->due_ms=0;
        return false;
    }
    if (!set_deadline(o,now,P3_LEASE_TIMEOUT_MS)) return false;
    o->state=P3_PROVEN;
    return true;
}
bool p3_lease_current(p3_owner *o, uint64_t now)
{
    return advance(o,now) && o->state==P3_PROVEN;
}
void p3_tick(p3_owner *o, uint64_t now)
{
    (void)advance(o,now);
}
