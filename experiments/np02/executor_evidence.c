#include "executor_evidence.h"

#include <stddef.h>

static bool valid(const np02_gate *g) {
    return g != NULL && g->initialized && g->owner != NULL
           && g->owner->initialized;
}
static bool same(tp_ticket a, tp_ticket b) {
    return a.epoch == b.epoch && a.serial == b.serial
           && a.owner_id == b.owner_id;
}
static np02_job *find(np02_gate *g, tp_ticket t) {
    if (!valid(g)) return NULL;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (g->jobs[i].live && same(g->jobs[i].ticket, t))
            return &g->jobs[i];
    }
    return NULL;
}
static np02_status fault(np02_gate *g, tp_ticket ticket) {
    if (!valid(g)) return NP02_INVALID;
    /* A slot should always correspond to an NP-01 live ticket. If that
     * invariant is broken, the entire owner is untrusted. */
    if (tp_timeout(g->owner, ticket) != TP_QUARANTINED_RESULT)
        g->owner->state = TP_QUARANTINED;
    return NP02_QUARANTINED;
}
static bool quarantined(np02_gate *g) {
    return g->owner->state == TP_QUARANTINED;
}

np02_status np02_init(np02_gate *g, tp_owner *owner) {
    if (g == NULL || owner == NULL || !owner->initialized)
        return NP02_INVALID;
    if (g->initialized) return NP02_BLOCKED;
    if (g->active_count != 0 || g->owner != NULL)
        return NP02_INVALID;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (g->jobs[i].live || g->jobs[i].cancel_issued)
            return NP02_INVALID;
    }
    if (owner->state != TP_OFFLINE || owner->active_count != 0)
        return NP02_BLOCKED;
    *g = (np02_gate){0};
    g->owner = owner;
    g->initialized = true;
    return NP02_OK;
}

np02_status np02_attach(np02_gate *g, tp_ticket ticket) {
    if (!valid(g)) return NP02_INVALID;
    if (quarantined(g)) return NP02_QUARANTINED;
    if (find(g, ticket) != NULL) return NP02_REJECT;
    if (!tp_can_send(g->owner, ticket)) return NP02_STALE;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (!g->jobs[i].live) {
            g->jobs[i] = (np02_job){0};
            g->jobs[i].ticket = ticket;
            g->jobs[i].live = true;
            ++g->active_count;
            return NP02_OK;
        }
    }
    /* NP-01 can have at most eight live jobs. A ninth matching ticket is
     * therefore an invariant violation rather than a retry opportunity. */
    return fault(g, ticket);
}

np02_status np02_wifi_lost(np02_gate *g) {
    if (!valid(g)) return NP02_INVALID;
    const tp_result result = tp_wifi_lost(g->owner);
    if (result == TP_QUARANTINED_RESULT) return NP02_QUARANTINED;
    if (result == TP_OK) return NP02_OK;
    return NP02_BLOCKED;
}

np02_status np02_cancel_next(np02_gate *g, tp_ticket *out) {
    if (!valid(g) || out == NULL) return NP02_INVALID;
    if (quarantined(g)) return NP02_QUARANTINED;
    tp_ticket ticket = {0};
    const tp_result result = tp_take_cancel(g->owner, &ticket);
    if (result == TP_QUARANTINED_RESULT) return NP02_QUARANTINED;
    if (result == TP_BLOCKED) return NP02_BLOCKED;
    if (result == TP_EMPTY) return NP02_EMPTY;
    if (result != TP_OK) return NP02_INVALID;
    np02_job *job = find(g, ticket);
    if (job == NULL || job->cancel_issued) return fault(g, ticket);
    job->cancel_issued = true;
    *out = ticket;
    return NP02_OK;
}

np02_status np02_cancel_result(np02_gate *g, tp_ticket ticket,
                               bool dispatch_accepted) {
    if (!valid(g)) return NP02_INVALID;
    if (quarantined(g)) return NP02_QUARANTINED;
    np02_job *job = find(g, ticket);
    if (job == NULL) return NP02_STALE;
    if (!job->cancel_issued || job->cancel_accepted)
        return fault(g, ticket);
    if (!dispatch_accepted) {
        (void)tp_cancel_failed(g->owner, ticket);
        return NP02_QUARANTINED;
    }
    job->cancel_accepted = true;
    return NP02_OK;
}

np02_status np02_evidence(np02_gate *g, tp_ticket ticket,
                          np02_stage stage, bool passed,
                          tp_outcome outcome) {
    if (!valid(g)) return NP02_INVALID;
    if (quarantined(g)) return NP02_QUARANTINED;
    np02_job *job = find(g, ticket);
    if (job == NULL) return NP02_STALE;
    if (!passed || stage >= NP02_STAGES || (int)stage < 0
        || job->next_stage != (uint8_t)stage) {
        return fault(g, ticket);
    }
    if (stage == NP02_IO_RETURN) {
        if (outcome != TP_KNOWN_SUCCESS && outcome != TP_KNOWN_NO_EFFECT)
            return fault(g, ticket);
        job->outcome = outcome;
    } else if (outcome != TP_KNOWN_SUCCESS) {
        return fault(g, ticket);
    }
    ++job->next_stage;
    return NP02_OK;
}

np02_status np02_publish(np02_gate *g, tp_ticket ticket) {
    if (!valid(g)) return NP02_INVALID;
    if (quarantined(g)) return NP02_QUARANTINED;
    np02_job *job = find(g, ticket);
    if (job == NULL) return NP02_STALE;
    if (job->next_stage != NP02_STAGES) return NP02_WAIT;
    const tp_result done = tp_finish(g->owner, ticket, job->outcome, true);
    if (done != TP_ACCEPTED && done != TP_DROPPED)
        return fault(g, ticket);
    *job = (np02_job){0};
    --g->active_count;
    return done == TP_ACCEPTED ? NP02_PUBLISHED : NP02_DROPPED;
}

np02_status np02_deadline(np02_gate *g, tp_ticket ticket) {
    if (!valid(g)) return NP02_INVALID;
    if (quarantined(g)) return NP02_QUARANTINED;
    if (find(g, ticket) == NULL) return NP02_STALE;
    return fault(g, ticket);
}

np02_status np02_witness_error(np02_gate *g, tp_ticket ticket) {
    return np02_deadline(g, ticket);
}

np02_status np02_global_fault(np02_gate *g) {
    if (!valid(g)) return NP02_INVALID;
    /* A missing event means we cannot know which ticket remains active.
     * Do not try to recover by draining known slots and reopening. */
    g->owner->state = TP_QUARANTINED;
    return NP02_QUARANTINED;
}
