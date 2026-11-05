#include "http_worker.h"

#include <stddef.h>

static bool valid(const np03_executor *ex) {
    return ex != NULL && ex->initialized && ex->gate != NULL
        && ex->gate->initialized && ex->gate->owner != NULL
        && ex->gate->owner->initialized;
}
static bool same(tp_ticket a, tp_ticket b) {
    return a.epoch == b.epoch && a.serial == b.serial
        && a.owner_id == b.owner_id;
}
static np03_slot *slot(np03_executor *ex, tp_ticket t) {
    if (!valid(ex)) return NULL;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (ex->slots[i].phase != NP03_SLOT_FREE &&
            same(ex->slots[i].ticket,t)) return &ex->slots[i];
    }
    return NULL;
}
static bool gate_has(const np02_gate *g, tp_ticket ticket) {
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (g->jobs[i].live && same(g->jobs[i].ticket,ticket)) return true;
    }
    return false;
}
static np03_status fault(np03_executor *ex) {
    if (!valid(ex)) return NP03_INVALID;
    (void)np02_global_fault(ex->gate);
    return NP03_QUARANTINED;
}
static bool stopped(np03_executor *ex) {
    return ex->gate->owner->state == TP_QUARANTINED;
}
static bool enter(np03_executor *ex) {
    if (ex->busy) {
        (void)fault(ex);
        return false;
    }
    return true;
}

np03_status np03_init(np03_executor *ex, np02_gate *gate) {
    if (ex == NULL || gate == NULL || !gate->initialized ||
        gate->owner == NULL || !gate->owner->initialized) return NP03_INVALID;
    if (ex->initialized) return NP03_BLOCKED;
    if (ex->gate != NULL || ex->busy) return NP03_INVALID;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i)
        if (ex->slots[i].phase != NP03_SLOT_FREE) return NP03_INVALID;
    if (gate->owner->state != TP_OFFLINE || gate->active_count != 0)
        return NP03_BLOCKED;
    *ex = (np03_executor){0};
    ex->initialized = true;
    ex->gate = gate;
    return NP03_OK;
}

np03_status np03_bind(np03_executor *ex, tp_ticket ticket) {
    if (!valid(ex)) return NP03_INVALID;
    if (!enter(ex)) return NP03_QUARANTINED;
    if (stopped(ex)) return NP03_QUARANTINED;
    if (slot(ex,ticket)) return NP03_REJECT;
    if (!tp_can_send(ex->gate->owner,ticket) ||
        !gate_has(ex->gate,ticket)) return NP03_STALE;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (ex->slots[i].phase == NP03_SLOT_FREE) {
            ex->slots[i] = (np03_slot){.ticket=ticket, .phase=NP03_SLOT_BOUND};
            return NP03_OK;
        }
    }
    return fault(ex);
}

np03_status np03_run_once(np03_executor *ex, tp_ticket ticket,
                           const np03_http_backend *b, void *context) {
    if (!valid(ex)) return NP03_INVALID;
    if (!enter(ex)) return NP03_QUARANTINED;
    if (stopped(ex)) return NP03_QUARANTINED;
    np03_slot *s = slot(ex,ticket);
    if (s == NULL) return NP03_STALE;
    if (s->phase != NP03_SLOT_BOUND) return NP03_REJECT;
    /* Consume single attempt before invoking any external SDK callback. */
    s->phase = NP03_SLOT_RUNNING;
    if (!tp_can_send(ex->gate->owner,ticket) ||
        !gate_has(ex->gate,ticket) || b == NULL || b->init == NULL ||
        b->perform == NULL || b->classify == NULL || b->close == NULL ||
        b->cleanup == NULL) return fault(ex);

    ex->busy = true;
    void *handle = b->init(context);
    if (handle == NULL) {
        ex->busy = false;
        return fault(ex);
    }

    bool evidence_ok = false;
    const int perform_rc = b->perform(context, handle);
    if (perform_rc == 0 && !stopped(ex)) {
        const tp_outcome outcome = b->classify(context,handle);
        if (outcome == TP_KNOWN_SUCCESS || outcome == TP_KNOWN_NO_EFFECT) {
            evidence_ok = np02_evidence(ex->gate,ticket,NP02_IO_RETURN,
                                        true,outcome) == NP02_OK;
        }
    }
    if (!evidence_ok) (void)fault(ex);

    /* The handle belongs exclusively to this function, which cannot retry.
     * SDK v5.5.6 cleanup may close internally and ignores that close status;
     * preserving the explicit prior-close result is therefore mandatory. */
    const int close_rc = b->close(context,handle);
    if (close_rc != 0 || !evidence_ok ||
        np02_evidence(ex->gate,ticket,NP02_CLOSE_OK,true,
                      TP_KNOWN_SUCCESS) != NP02_OK) {
        evidence_ok = false;
        (void)fault(ex);
    }

    const int cleanup_rc = b->cleanup(context,handle);
    /* Do not reference 'handle' hereafter, even on cleanup failure. */
    handle = NULL;
    (void)handle;
    if (cleanup_rc != 0 || !evidence_ok ||
        np02_evidence(ex->gate,ticket,NP02_CLEANUP_OK,true,
                      TP_KNOWN_SUCCESS) != NP02_OK) {
        evidence_ok = false;
        (void)fault(ex);
    }
    ex->busy = false;
    if (!evidence_ok || stopped(ex)) return NP03_QUARANTINED;
    s->phase = NP03_SLOT_CLEANED;
    return NP03_AWAIT_EXTERNAL_PROOFS;
}

np03_status np03_worker_joined(np03_executor *ex, tp_ticket ticket,
                               bool externally_confirmed) {
    if (!valid(ex)) return NP03_INVALID;
    if (!enter(ex)) return NP03_QUARANTINED;
    if (stopped(ex)) return NP03_QUARANTINED;
    np03_slot *s = slot(ex,ticket);
    if (!s) return NP03_STALE;
    if (s->phase != NP03_SLOT_CLEANED) return NP03_BLOCKED;
    if (!externally_confirmed ||
        np02_evidence(ex->gate,ticket,NP02_WORKER_EXITED,true,
                      TP_KNOWN_SUCCESS) != NP02_OK) return fault(ex);
    s->phase = NP03_SLOT_JOINED;
    return NP03_OK;
}

np03_status np03_callbacks_quiesced(np03_executor *ex, tp_ticket ticket,
                                    bool externally_confirmed) {
    if (!valid(ex)) return NP03_INVALID;
    if (!enter(ex)) return NP03_QUARANTINED;
    if (stopped(ex)) return NP03_QUARANTINED;
    np03_slot *s = slot(ex,ticket);
    if (!s) return NP03_STALE;
    if (s->phase != NP03_SLOT_JOINED) return NP03_BLOCKED;
    if (!externally_confirmed ||
        np02_evidence(ex->gate,ticket,NP02_CALLBACKS_QUIESCED,true,
                      TP_KNOWN_SUCCESS) != NP02_OK) return fault(ex);
    s->phase = NP03_SLOT_QUIESCED;
    return NP03_OK;
}

np03_status np03_publish(np03_executor *ex, tp_ticket ticket) {
    if (!valid(ex)) return NP03_INVALID;
    if (!enter(ex)) return NP03_QUARANTINED;
    if (stopped(ex)) return NP03_QUARANTINED;
    np03_slot *s = slot(ex,ticket);
    if (!s) return NP03_STALE;
    if (s->phase != NP03_SLOT_QUIESCED) return NP03_WAIT;
    np02_status result = np02_publish(ex->gate,ticket);
    if (result != NP02_PUBLISHED && result != NP02_DROPPED)
        return fault(ex);
    *s = (np03_slot){0};
    return result == NP02_PUBLISHED ? NP03_PUBLISHED : NP03_DROPPED;
}

np03_status np03_wifi_lost(np03_executor *ex) {
    if (!valid(ex)) return NP03_INVALID;
    if (!enter(ex)) return NP03_QUARANTINED;
    if (stopped(ex)) return NP03_QUARANTINED;
    np02_status result = np02_wifi_lost(ex->gate);
    if (result == NP02_OK) return NP03_OK;
    if (result == NP02_BLOCKED) return NP03_BLOCKED;
    return fault(ex);
}
