#include "release_proof.h"
#include <stddef.h>

static bool same(tp_ticket a,tp_ticket b) {
    return a.epoch==b.epoch && a.serial==b.serial && a.owner_id==b.owner_id;
}
static bool valid(const np07_release *r) {
    return r!=NULL && r->armed && r->session!=NULL && r->session->initialized;
}
static np07_status check(const np07_release *r,tp_ticket t) {
    if (!valid(r)) return NP07_INVALID;
    if (!same(r->ticket,t)) return NP07_STALE;
    return NP07_OK;
}
unsigned np07_evidence(const np07_release *r) {
    return valid(r) ? atomic_load_explicit(&r->evidence,memory_order_seq_cst) : 0U;
}
static bool stopped(const np07_release *r) {
    return (atomic_load_explicit(&r->session->callback_word,
                                memory_order_seq_cst)&NP06_STOP_MASK)!=0U;
}
static np07_status fault_matching(np07_release *r) {
    (void)atomic_fetch_or_explicit(&r->evidence,NP07_FATAL,
                                   memory_order_seq_cst);
    return NP07_QUARANTINED;
}
np07_status np07_arm(np07_release *r,np06_session *session,tp_ticket t) {
    if (r==NULL || session==NULL || !session->initialized) return NP07_INVALID;
    if (r->armed) return NP07_BLOCKED;
    if (r->session!=NULL || r->ticket.epoch!=0U ||
        r->ticket.serial!=0U || r->ticket.owner_id!=0U ||
        atomic_load_explicit(&r->evidence,memory_order_relaxed)!=0U)
        return NP07_INVALID;
    if (t.epoch==0U || t.serial==0U || t.owner_id==0U ||
        !same(session->ticket,t) || np06_get_phase(session)!=NP06_BOUND)
        return NP07_INVALID;
    atomic_init(&r->evidence,0U);
    r->session=session;
    r->ticket=t;
    r->armed=true;
    return NP07_OK;
}
np07_status np07_fault(np07_release *r,tp_ticket t) {
    const np07_status c=check(r,t);
    return c==NP07_OK ? fault_matching(r) : c;
}
np07_status np07_note_created(np07_release *r,tp_ticket t) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP07_QUARANTINED;
    if ((bits&NP07_INIT_CREATED)!=0U || np06_get_phase(r->session)!=NP06_ACTIVE)
        return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,NP07_INIT_CREATED,memory_order_seq_cst);
    return NP07_OK;
}
np07_status np07_note_application(np07_release *r,tp_ticket t,
                                   tp_outcome outcome) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP07_QUARANTINED;
    if ((bits&NP07_INIT_CREATED)==0U ||
        (bits&(NP07_APPLICATION_OK|NP07_CLOSE_ATTEMPTED))!=0U ||
        (outcome!=TP_KNOWN_SUCCESS && outcome!=TP_KNOWN_NO_EFFECT))
        return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,NP07_APPLICATION_OK,memory_order_seq_cst);
    return NP07_OK;
}
np07_status np07_note_close(np07_release *r,tp_ticket t,bool ok) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_INIT_CREATED)==0U || (bits&NP07_CLOSE_ATTEMPTED)!=0U)
        return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,
        NP07_CLOSE_ATTEMPTED|(ok?NP07_CLOSE_OK:NP07_FATAL),
        memory_order_seq_cst);
    return (ok && (bits&NP07_FATAL)==0U) ? NP07_OK : NP07_QUARANTINED;
}
np07_status np07_note_cleanup(np07_release *r,tp_ticket t,bool ok) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    const unsigned bits=np07_evidence(r);
    /* Cleanup MUST still be recorded once even after close failed. */
    if ((bits&NP07_CLOSE_ATTEMPTED)==0U ||
        (bits&NP07_CLEANUP_ATTEMPTED)!=0U)
        return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,
        NP07_CLEANUP_ATTEMPTED|(ok?NP07_CLEANUP_OK:NP07_FATAL),
        memory_order_seq_cst);
    return (ok && (bits&NP07_FATAL)==0U) ? NP07_OK : NP07_QUARANTINED;
}
np07_status np07_note_run(np07_release *r,tp_ticket t,np03_status result) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP07_QUARANTINED;
    if (result!=NP03_AWAIT_EXTERNAL_PROOFS ||
        (bits&NP07_HTTP_REQUIRED & ~NP07_NP03_RUN_OK)!=
        (NP07_HTTP_REQUIRED & ~NP07_NP03_RUN_OK) ||
        (bits&NP07_NP03_RUN_OK)!=0U) return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,NP07_NP03_RUN_OK,memory_order_seq_cst);
    return NP07_OK;
}
np07_status np07_note_unregistered(np07_release *r,tp_ticket t,bool sdk_ok) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP07_QUARANTINED;
    if ((bits&NP07_UNREGISTERED)!=0U) return fault_matching(r);
    if (!stopped(r) || np06_get_phase(r->session)!=NP06_PARKED ||
        (bits&NP07_HTTP_REQUIRED)!=NP07_HTTP_REQUIRED) return NP07_WAIT;
    if (!sdk_ok) return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,NP07_UNREGISTERED,memory_order_seq_cst);
    return NP07_OK;
}
np07_status np07_note_barrier(np07_release *r,tp_ticket t,
                              bool externally_proved) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP07_QUARANTINED;
    if ((bits&NP07_CALLBACKS_DRAINED)!=0U) return fault_matching(r);
    if ((bits&NP07_UNREGISTERED)==0U || !stopped(r) ||
        np06_get_phase(r->session)!=NP06_PARKED) return NP07_BLOCKED;
    if (np06_callback_count(r->session)!=0U) return NP07_WAIT;
    if (!externally_proved) return fault_matching(r);
    atomic_fetch_or_explicit(&r->evidence,NP07_CALLBACKS_DRAINED,
                             memory_order_seq_cst);
    return NP07_OK;
}
np06_probe_result np07_worker_no_refs(void *context,tp_ticket t) {
    np07_release *r=(np07_release *)context;
    if (check(r,t)!=NP07_OK) return NP06_PROBE_FAILED;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP06_PROBE_FAILED;
    if ((bits&NP07_HTTP_REQUIRED)!=NP07_HTTP_REQUIRED ||
        np06_get_phase(r->session)!=NP06_PARKED) return NP06_PROBE_PENDING;
    return NP06_PROBE_VERIFIED;
}
np06_probe_result np07_callbacks_quiesced(void *context,tp_ticket t) {
    np07_release *r=(np07_release *)context;
    if (check(r,t)!=NP07_OK) return NP06_PROBE_FAILED;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP06_PROBE_FAILED;
    if ((bits&(NP07_UNREGISTERED|NP07_CALLBACKS_DRAINED)) !=
        (NP07_UNREGISTERED|NP07_CALLBACKS_DRAINED) ||
        !stopped(r) || np06_callback_count(r->session)!=0U ||
        np06_get_phase(r->session)!=NP06_PARKED)
        return NP06_PROBE_PENDING;
    return NP06_PROBE_VERIFIED;
}
np07_status np07_owner_verify(np07_release *r,tp_ticket t) {
    np07_status c=check(r,t); if(c!=NP07_OK) return c;
    if ((np07_evidence(r)&NP07_FATAL)!=0U ||
        np06_get_phase(r->session)==NP06_DEAD) return NP07_QUARANTINED;
    const np06_probes p={np07_worker_no_refs,np07_callbacks_quiesced,r};
    const np06_result result=np06_owner_verify(r->session,t,p);
    if (result==NP06_ELIGIBLE) return NP07_ELIGIBLE;
    if (result==NP06_QUARANTINED) return fault_matching(r);
    return result==NP06_WAIT ? NP07_WAIT : NP07_INVALID;
}

/* NP03 mock backend tracer. Never retains or touches a handle after
 * the delegate cleanup call. Real SDK adapter is not connected. */
static void *tr_init(void *arg) {
    np07_http_trace *t=(np07_http_trace *)arg;
    if (t==NULL || t->ledger==NULL || t->delegate.init==NULL) return NULL;
    void *h=t->delegate.init(t->delegate_context);
    if (h==NULL) (void)np07_fault(t->ledger,t->ticket);
    else (void)np07_note_created(t->ledger,t->ticket);
    return h;
}
static int tr_perform(void *arg,void *h) {
    np07_http_trace *t=(np07_http_trace *)arg;
    if(t==NULL || t->delegate.perform==NULL || h==NULL) return -1;
    int rc=t->delegate.perform(t->delegate_context,h);
    if(rc!=0) (void)np07_fault(t->ledger,t->ticket);
    return rc;
}
static tp_outcome tr_classify(void *arg,void *h) {
    np07_http_trace *t=(np07_http_trace *)arg;
    if(t==NULL || t->delegate.classify==NULL || h==NULL) return TP_AMBIGUOUS;
    tp_outcome v=t->delegate.classify(t->delegate_context,h);
    (void)np07_note_application(t->ledger,t->ticket,v);
    return v;
}
static int tr_close(void *arg,void *h) {
    np07_http_trace *t=(np07_http_trace *)arg;
    if(t==NULL || t->delegate.close==NULL || h==NULL) return -1;
    int rc=t->delegate.close(t->delegate_context,h);
    (void)np07_note_close(t->ledger,t->ticket,rc==0);
    return rc;
}
static int tr_cleanup(void *arg,void *h) {
    np07_http_trace *t=(np07_http_trace *)arg;
    if(t==NULL || t->delegate.cleanup==NULL || h==NULL) return -1;
    int rc=t->delegate.cleanup(t->delegate_context,h);
    (void)np07_note_cleanup(t->ledger,t->ticket,rc==0);
    /* From here, h is an invalid resource even when cleanup fails. */
    return rc;
}
const np03_http_backend *np07_trace_backend(void) {
    static const np03_http_backend backend={
        tr_init,tr_perform,tr_classify,tr_close,tr_cleanup
    };
    return &backend;
}
