#include "worker_contract.h"

#include <stddef.h>

static bool matches(const np06_session *s, tp_ticket t) {
    return s->ticket.epoch == t.epoch &&
           s->ticket.serial == t.serial &&
           s->ticket.owner_id == t.owner_id;
}
static bool valid(const np06_session *s) {
    return s != NULL && s->initialized;
}
static np06_result fault(np06_session *s) {
    if (!valid(s)) return NP06_INVALID;
    atomic_store_explicit(&s->phase, (unsigned)NP06_DEAD, memory_order_release);
    (void)atomic_fetch_or_explicit(&s->callback_word, NP06_STOP_MASK,
                                  memory_order_seq_cst);
    return NP06_QUARANTINED;
}
np06_phase np06_get_phase(const np06_session *s) {
    if (!valid(s)) return NP06_EMPTY;
    return (np06_phase)atomic_load_explicit(&s->phase, memory_order_acquire);
}
uint32_t np06_callback_count(const np06_session *s) {
    if (!valid(s)) return 0;
    return atomic_load_explicit(&s->callback_word,memory_order_seq_cst)
           & NP06_COUNT_MASK;
}
np06_result np06_init(np06_session *s) {
    if (s == NULL) return NP06_INVALID;
    if (s->initialized) return NP06_BLOCKED;
    if (atomic_load_explicit(&s->phase,memory_order_relaxed) != NP06_EMPTY ||
        atomic_load_explicit(&s->callback_word,memory_order_relaxed) != 0U ||
        s->ticket.epoch || s->ticket.serial || s->ticket.owner_id ||
        s->start_tick || s->deadline_ticks) return NP06_INVALID;
    atomic_init(&s->phase,NP06_EMPTY);
    atomic_init(&s->callback_word,0U);
    s->initialized=true;
    return NP06_OK;
}
np06_result np06_bind(np06_session *s, tp_ticket ticket,
                      uint32_t now_tick, uint32_t budget_ticks) {
    if (!valid(s)) return NP06_INVALID;
    if (np06_get_phase(s) != NP06_EMPTY) return NP06_BLOCKED;
    if (!ticket.epoch || !ticket.serial || !ticket.owner_id ||
        budget_ticks == 0 || budget_ticks > NP06_MAX_DEADLINE)
        return NP06_INVALID;
    s->ticket=ticket;
    s->start_tick=now_tick;
    s->deadline_ticks=budget_ticks;
    atomic_store_explicit(&s->phase,NP06_BOUND,memory_order_release);
    return NP06_OK;
}
np06_result np06_worker_begin(np06_session *s, tp_ticket t) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    if ((atomic_load_explicit(&s->callback_word,memory_order_seq_cst)
         & NP06_STOP_MASK) != 0U) return NP06_BLOCKED;
    unsigned expected=NP06_BOUND;
    if (!atomic_compare_exchange_strong_explicit(&s->phase,&expected,
          NP06_ACTIVE,memory_order_acq_rel,memory_order_acquire))
        return expected == NP06_DEAD ? NP06_QUARANTINED : NP06_REJECT;
    /* Detect STOP racing admission; cannot enforce real I/O ordering
     * without a platform-level synchronizing barrier. */
    if ((atomic_load_explicit(&s->callback_word,memory_order_seq_cst)
         & NP06_STOP_MASK) != 0U) return fault(s);
    return NP06_OK;
}
np06_result np06_worker_park(np06_session *s, tp_ticket t) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    unsigned expected=NP06_ACTIVE;
    if (!atomic_compare_exchange_strong_explicit(&s->phase,&expected,
          NP06_PARKED,memory_order_acq_rel,memory_order_acquire))
        return expected == NP06_DEAD ? NP06_QUARANTINED :
               expected == NP06_BOUND ? fault(s) : NP06_REJECT;
    return NP06_OK;
}
np06_result np06_callback_enter(np06_session *s, tp_ticket t) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    const np06_phase phase=np06_get_phase(s);
    if (phase != NP06_ACTIVE && phase != NP06_PARKED)
        return phase == NP06_DEAD ? NP06_QUARANTINED : NP06_BLOCKED;
    unsigned current=atomic_load_explicit(&s->callback_word,memory_order_seq_cst);
    for (;;) {
        if ((current & NP06_STOP_MASK) != 0U) return NP06_BLOCKED;
        if ((current & NP06_COUNT_MASK) == NP06_COUNT_MASK) return fault(s);
        if (atomic_compare_exchange_weak_explicit(&s->callback_word,&current,
               current+1U,memory_order_seq_cst,memory_order_seq_cst)) {
            if (np06_get_phase(s) == NP06_DEAD) {
                (void)np06_callback_leave(s,t);
                return NP06_QUARANTINED;
            }
            return NP06_OK;
        }
    }
}
np06_result np06_callback_leave(np06_session *s, tp_ticket t) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    unsigned current=atomic_load_explicit(&s->callback_word,memory_order_seq_cst);
    for (;;) {
        if ((current & NP06_COUNT_MASK) == 0U) return fault(s);
        if (atomic_compare_exchange_weak_explicit(&s->callback_word,&current,
               current-1U,memory_order_seq_cst,memory_order_seq_cst)) return NP06_OK;
    }
}
np06_result np06_owner_stop(np06_session *s, tp_ticket t) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    if (np06_get_phase(s)==NP06_DEAD) return NP06_QUARANTINED;
    (void)atomic_fetch_or_explicit(&s->callback_word,NP06_STOP_MASK,
                                  memory_order_seq_cst);
    return NP06_OK;
}
np06_result np06_owner_deadline(np06_session *s, tp_ticket t,
                                uint32_t now_tick) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    const np06_phase phase=np06_get_phase(s);
    if (phase==NP06_DEAD) return NP06_QUARANTINED;
    if (phase==NP06_RELEASE_CANDIDATE) return NP06_ELIGIBLE;
    if (phase==NP06_EMPTY) return NP06_INVALID;
    if ((uint32_t)(now_tick-s->start_tick) >= s->deadline_ticks)
        return fault(s);
    return NP06_WAIT;
}
np06_result np06_owner_verify(np06_session *s, tp_ticket t,
                              np06_probes probes) {
    if (!valid(s)) return NP06_INVALID;
    if (!matches(s,t)) return NP06_STALE;
    if (np06_get_phase(s)==NP06_DEAD) return NP06_QUARANTINED;
    if (np06_get_phase(s)==NP06_RELEASE_CANDIDATE) return NP06_ELIGIBLE;
    if ((atomic_load_explicit(&s->callback_word,memory_order_seq_cst)
         & NP06_STOP_MASK)==0U) return NP06_WAIT;
    if (np06_get_phase(s)!=NP06_PARKED ||
        np06_callback_count(s)!=0U) return NP06_WAIT;
    if (probes.worker_no_refs==NULL || probes.callbacks_unregistered==NULL)
        return NP06_INVALID;
    const np06_probe_result worker=probes.worker_no_refs(probes.context,t);
    if (worker!=NP06_PROBE_PENDING && worker!=NP06_PROBE_VERIFIED)
        return fault(s);
    if (worker==NP06_PROBE_PENDING) return NP06_WAIT;
    const np06_probe_result callbacks=
        probes.callbacks_unregistered(probes.context,t);
    if (callbacks!=NP06_PROBE_PENDING && callbacks!=NP06_PROBE_VERIFIED)
        return fault(s);
    if (callbacks==NP06_PROBE_PENDING) return NP06_WAIT;
    /* A callback cannot enter since STOP, and active count remains zero.
     * Platform probes are NOT a cryptographic or hardware assertion. */
    if (np06_callback_count(s)!=0U) return fault(s);
    unsigned expected=NP06_PARKED;
    if (!atomic_compare_exchange_strong_explicit(&s->phase,&expected,
          NP06_RELEASE_CANDIDATE,memory_order_acq_rel,memory_order_acquire))
        return fault(s);
    return NP06_ELIGIBLE;
}
