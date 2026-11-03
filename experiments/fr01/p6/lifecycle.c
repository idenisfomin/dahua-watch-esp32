#include "lifecycle.h"
#include <stddef.h>

/* Terminal condition prevents model admission even if callback is missed. */
static void terminal(p6_runtime *r,uint64_t now)
{
    if (!r) return;
    r->terminal=true;
    if (r->initialized && r->bridge.owner.initialized)
        p5_hint(&r->bridge.owner,P3_HINT_QUEUE_FAULT,now);
}

static bool matching(d_ticket a,d_ticket b)
{
    return a.slot==b.slot && a.epoch==b.epoch && a.serial==b.serial;
}

bool p6_init(p6_runtime *r,uint64_t now)
{
    if(!r) return false;
    if(r->initialized) {
        terminal(r,now>=r->last_observed_ms?now:r->last_observed_ms);
        return false;
    }
    r->initialized=true;
    r->observed=false;
    r->last_observed_ms=now;
    if(!p5_rtos_init(&r->bridge,now)) {
        terminal(r,now);
        return false;
    }
    return true;
}

p5_action p6_step(p6_runtime *r,uint64_t now)
{
    const p5_action fault={P5_FAULT_INTENT,{0}};
    if(!r||!r->initialized) return fault;
    if(r->terminal) return fault;
    if(now<r->last_observed_ms ||
       (r->observed && now-r->last_observed_ms>P6_MAX_GAP_MS)) {
        terminal(r,now>=r->last_observed_ms?now:r->last_observed_ms);
        return fault;
    }
    r->observed=true;
    r->last_observed_ms=now;
    p5_action a=p5_rtos_pump(&r->bridge,now);
    if(a.kind==P5_FAULT_INTENT) {
        terminal(r,now);
        return fault;
    }
    if(a.kind==P5_CANCEL_INTENT) {
        if(a.ticket.slot>=P2_SLOTS) {
            terminal(r,now);
            return fault;
        }
        p6_mock_slot *s=&r->resources[a.ticket.slot];
        if(!s->live||s->cancel_sent||!matching(s->ticket,a.ticket)) {
            terminal(r,now);
            return fault;
        }
        s->cancel_sent=true;
    }
    return a;
}
bool p6_mock_admit(p6_runtime *r,bool ap,bool ip,uint64_t now,d_ticket *out)
{
    if(!r||!r->initialized||r->terminal||!out) return false;
    if(atomic_load(&r->bridge.overflowed)) {
        terminal(r,now>=r->last_observed_ms?now:r->last_observed_ms);
        return false;
    }
    /* Deadline must be observed before attempting admission. A caller
     * may use the same timestamp as the last periodic step. */
    if(now<r->last_observed_ms ||
       (r->observed && now-r->last_observed_ms>P6_MAX_GAP_MS)) {
        terminal(r,now>=r->last_observed_ms?now:r->last_observed_ms);
        return false;
    }
    d_ticket t={0};
    if(!p5_admit(&r->bridge.owner,ap,ip,now,&t)) return false;
    if(t.slot>=P2_SLOTS || r->active>=P2_SLOTS ||
       r->resources[t.slot].live) {
        /* Unable to account for resource created by P2: fail closed,
         * never advertise a valid operation. */
        p5_complete(&r->bridge.owner,t,false,now);
        terminal(r,now);
        return false;
    }
    r->resources[t.slot]=(p6_mock_slot){true,false,t};
    ++r->active;
    *out=t;
    return true;
}
bool p6_mock_retire(p6_runtime *r,d_ticket t,bool released,uint64_t now)
{
    if(!r||!r->initialized||r->terminal || t.slot>=P2_SLOTS) return false;
    /* Keep time monotonic and forbid retirement after known blocked
     * state; real adapters still need independent emergency cleanup. */
    if(now<r->last_observed_ms ||
       (r->observed && now-r->last_observed_ms>P6_MAX_GAP_MS)) {
        terminal(r,now>=r->last_observed_ms?now:r->last_observed_ms);
        return false;
    }
    p6_mock_slot *s=&r->resources[t.slot];
    if(!s->live || !matching(s->ticket,t)) return false;
    if(!released) {
        p5_complete(&r->bridge.owner,t,false,now);
        terminal(r,now);
        return false;
    }
    p5_complete(&r->bridge.owner,t,true,now);
    if(r->bridge.owner.model.drain.state==D_BLOCKED) {
        terminal(r,now);
        return false;
    }
    s->live=false;
    --r->active;
    return true;
}
