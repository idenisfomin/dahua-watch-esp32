#include "loop_owner.h"
#include <stddef.h>

static bool ticket_same(tp_ticket a,tp_ticket b) {
    return a.epoch==b.epoch && a.serial==b.serial && a.owner_id==b.owner_id;
}
static bool valid(const np08_owner *o) {
    return o!=NULL && o->initialized && o->session!=NULL &&
           o->session->initialized;
}
np08_phase np08_get_phase(const np08_owner *o) {
    return valid(o)?(np08_phase)atomic_load_explicit(&o->phase,memory_order_acquire)
                   :NP08_ZERO;
}
uint32_t np08_lease_count(const np08_owner *o) {
    return valid(o)?(atomic_load_explicit(&o->leases,memory_order_seq_cst)&NP08_COUNT):0U;
}
static np08_status check(const np08_owner *o,tp_ticket t) {
    if(!valid(o)) return NP08_INVALID;
    return ticket_same(o->ticket,t)?NP08_OK:NP08_STALE;
}
static np08_status fault(np08_owner *o) {
    if(!valid(o)) return NP08_INVALID;
    (void)atomic_fetch_or_explicit(&o->leases,NP08_STOP,memory_order_seq_cst);
    atomic_store_explicit(&o->phase,NP08_FAILED,memory_order_release);
    return NP08_QUARANTINED;
}
np08_status np08_init(np08_owner *o,np06_session *session,tp_ticket t) {
    if(o==NULL || session==NULL || !session->initialized) return NP08_INVALID;
    if(o->initialized) return NP08_BLOCKED;
    if(o->session!=NULL || o->dispatching ||
       atomic_load_explicit(&o->phase,memory_order_relaxed)!=NP08_ZERO ||
       atomic_load_explicit(&o->leases,memory_order_relaxed)!=0U ||
       o->ticket.epoch || o->ticket.serial || o->ticket.owner_id)
        return NP08_INVALID;
    if(t.epoch==0 || t.serial==0 || t.owner_id==0 ||
       !ticket_same(session->ticket,t) || np06_get_phase(session)!=NP06_BOUND)
        return NP08_INVALID;
    atomic_init(&o->phase,NP08_READY);
    atomic_init(&o->leases,0U);
    o->ticket=t;
    o->session=session;
    o->initialized=true;
    return NP08_OK;
}
np08_status np08_owner_registered(np08_owner *o,tp_ticket t,bool ok) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    if(np08_get_phase(o)!=NP08_READY) return NP08_BLOCKED;
    if(!ok) return fault(o);
    unsigned expected=NP08_READY;
    if(!atomic_compare_exchange_strong_explicit(&o->phase,&expected,
       NP08_REGISTERED,memory_order_acq_rel,memory_order_acquire))
       return fault(o);
    return NP08_OK;
}
np08_status np08_begin_post(np08_owner *o,tp_ticket t,np08_lease *lease) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    if(lease==NULL || lease->held) return NP08_INVALID;
    if(np08_get_phase(o)!=NP08_REGISTERED) return NP08_BLOCKED;
    unsigned current=atomic_load_explicit(&o->leases,memory_order_seq_cst);
    for(;;) {
        if((current&NP08_STOP)!=0U) return NP08_BLOCKED;
        if((current&NP08_COUNT)==NP08_COUNT) return fault(o);
        if(atomic_compare_exchange_weak_explicit(&o->leases,&current,
             current+1U,memory_order_seq_cst,memory_order_seq_cst)) break;
    }
    lease->ticket=t;
    lease->held=true;
    /* STOP may have raced admission. This producer still owns a
     * lease, but should avoid sending if registration is now closed. */
    if(np08_get_phase(o)!=NP08_REGISTERED ||
       (atomic_load_explicit(&o->leases,memory_order_seq_cst)&NP08_STOP)!=0U)
        return NP08_WAIT; /* Caller MUST release the acquired lease. */
    return NP08_OK;
}
np08_status np08_end_post(np08_owner *o,np08_lease *lease,bool sdk_ok) {
    if(!valid(o) || lease==NULL) return NP08_INVALID;
    if(!lease->held) return fault(o);
    if(!ticket_same(o->ticket,lease->ticket)) return NP08_STALE;
    /* SDK failure must be published before the last lease is released;
     * otherwise owner can see zero leases and retire the loop first. */
    if(!sdk_ok) (void)fault(o);
    lease->held=false;
    unsigned current=atomic_load_explicit(&o->leases,memory_order_seq_cst);
    for(;;) {
        if((current&NP08_COUNT)==0U) return fault(o);
        if(atomic_compare_exchange_weak_explicit(&o->leases,&current,
             current-1U,memory_order_seq_cst,memory_order_seq_cst)) break;
    }
    return np08_get_phase(o)==NP08_FAILED ? NP08_QUARANTINED : NP08_OK;
}
np08_status np08_signal_fault(np08_owner *o,tp_ticket t) {
    np08_status c=check(o,t);
    return c==NP08_OK?fault(o):c;
}
np08_status np08_owner_dispatch_begin(np08_owner *o,tp_ticket t) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    if(o->dispatching) return fault(o);
    if(np08_get_phase(o)!=NP08_REGISTERED) return NP08_BLOCKED;
    o->dispatching=true;
    return NP08_OK;
}
np08_status np08_owner_dispatch_end(np08_owner *o,tp_ticket t,bool sdk_ok) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    if(!o->dispatching) return fault(o);
    o->dispatching=false;
    if(!sdk_ok) return fault(o);
    return np08_get_phase(o)==NP08_FAILED ? NP08_QUARANTINED : NP08_OK;
}
np08_status np08_owner_stop(np08_owner *o,tp_ticket t) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    np08_phase phase=np08_get_phase(o);
    if(phase==NP08_FAILED) return NP08_QUARANTINED;
    if(phase!=NP08_REGISTERED && phase!=NP08_STOPPED) return NP08_BLOCKED;
    (void)atomic_fetch_or_explicit(&o->leases,NP08_STOP,memory_order_seq_cst);
    if(np06_owner_stop(o->session,t)!=NP06_OK) return fault(o);
    if(phase==NP08_REGISTERED) {
        unsigned expected=NP08_REGISTERED;
        if(!atomic_compare_exchange_strong_explicit(&o->phase,&expected,
           NP08_STOPPED,memory_order_acq_rel,memory_order_acquire))
           return fault(o);
    }
    return np08_get_phase(o)==NP08_FAILED ? NP08_QUARANTINED : NP08_OK;
}
np08_status np08_owner_can_unregister(np08_owner *o,tp_ticket t) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    if(np08_get_phase(o)==NP08_FAILED) return NP08_QUARANTINED;
    if(np08_get_phase(o)!=NP08_STOPPED) return NP08_BLOCKED;
    if((atomic_load_explicit(&o->leases,memory_order_seq_cst)&NP08_STOP)==0U)
        return fault(o);
    if(o->dispatching || np08_lease_count(o)!=0U ||
       np06_get_phase(o->session)!=NP06_PARKED ||
       np06_callback_count(o->session)!=0U) return NP08_WAIT;
    /* The initial phase reads above may predate a concurrent SDK error.
     * That producer must publish FAILED before dropping its final lease;
     * once our seq_cst lease sample observed zero, re-read phase with
     * acquire ordering BEFORE any SDK unregister can be authorized. */
    const np08_phase final_phase=np08_get_phase(o);
    if(final_phase!=NP08_STOPPED)
        return final_phase==NP08_FAILED ? NP08_QUARANTINED : NP08_BLOCKED;
    if((atomic_load_explicit(&o->session->callback_word,
                             memory_order_seq_cst)&NP06_STOP_MASK)==0U)
        return fault(o);
    return NP08_OK;
}
np08_status np08_owner_unregistered(np08_owner *o,tp_ticket t,bool sdk_ok) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    const np08_status permission=np08_owner_can_unregister(o,t);
    if(permission!=NP08_OK) return permission;
    if(!sdk_ok) return fault(o);
    unsigned expected=NP08_STOPPED;
    if(!atomic_compare_exchange_strong_explicit(&o->phase,&expected,
       NP08_UNREGISTERED,memory_order_acq_rel,memory_order_acquire))
       return fault(o);
    return NP08_OK;
}
np08_status np08_owner_retire(np08_owner *o,tp_ticket t,bool sdk_ok) {
    np08_status c=check(o,t); if(c!=NP08_OK) return c;
    if(np08_get_phase(o)==NP08_FAILED) return NP08_QUARANTINED;
    if(np08_get_phase(o)!=NP08_UNREGISTERED) return NP08_BLOCKED;
    if(o->dispatching || np08_lease_count(o)!=0U) return NP08_WAIT;
    if(!sdk_ok) return fault(o);
    unsigned expected=NP08_UNREGISTERED;
    if(!atomic_compare_exchange_strong_explicit(&o->phase,&expected,
       NP08_DONE,memory_order_acq_rel,memory_order_acquire))
       return fault(o);
    return NP08_RETIRED;
}
