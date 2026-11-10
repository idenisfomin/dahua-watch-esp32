#include "owner_queue.h"

#include <limits.h>
#include <stddef.h>

_Static_assert(NP04_CAPACITY > 0 && NP04_CAPACITY <= UINT_MAX / 2U,
               "SPSC capacity must fit modulo arithmetic");

static bool valid(const np04_bus *b) {
    return b != NULL && b->initialized && b->executor != NULL
        && b->executor->initialized && b->executor->gate != NULL
        && b->executor->gate->initialized && b->executor->gate->owner != NULL
        && b->executor->gate->owner->initialized;
}

static np04_status fault(np04_bus *b) {
    (void)np02_global_fault(b->executor->gate);
    return NP04_QUARANTINED;
}

/* Called only by owner. No other task may call owner-side NP01/02/03. */
static np04_status sync_sticky(np04_bus *b) {
    const unsigned bits = atomic_load_explicit(&b->sticky, memory_order_seq_cst);
    if ((bits & (NP04_FLAG_FAULT | NP04_FLAG_OVERFLOW)) != 0U)
        return fault(b);
    if (b->executor->gate->owner->state == TP_QUARANTINED)
        return NP04_QUARANTINED;
    if ((bits & NP04_FLAG_WIFI_LOST) != 0U) {
        /* Re-applying loss in DRAINING/OFFLINE is benign; NP03 reports
         * BLOCKED for the redundant DRAINING transition. */
        const np03_status result = np03_wifi_lost(b->executor);
        if (result != NP03_OK && result != NP03_BLOCKED)
            return fault(b);
    }
    return NP04_OK;
}

/* Detect synchronous reentry into owner functions. Not a mutex. */
static bool owner_enter(np04_bus *b) {
    if (b->owner_busy) {
        (void)fault(b);
        return false;
    }
    b->owner_busy = true;
    return true;
}
static np04_status owner_leave(np04_bus *b, np04_status result) {
    b->owner_busy = false;
    /* A fault signalled while an owner callback ran must not be hidden by
     * a success response. The test does NOT prove a race-free admission
     * barrier with actual blocking network I/O. */
    if (sync_sticky(b) == NP04_QUARANTINED) return NP04_QUARANTINED;
    return result;
}

np04_status np04_init(np04_bus *b, np03_executor *ex,
                       np04_witness witness) {
    if (b == NULL || ex == NULL || !ex->initialized || ex->gate == NULL ||
        !ex->gate->initialized || ex->gate->owner == NULL ||
        !ex->gate->owner->initialized ||
        witness.worker_joined == NULL || witness.callbacks_quiesced == NULL)
        return NP04_INVALID;
    if (b->initialized) return NP04_BLOCKED;
    if (b->executor != NULL || b->owner_busy ||
        atomic_load_explicit(&b->read, memory_order_relaxed) != 0U ||
        atomic_load_explicit(&b->write, memory_order_relaxed) != 0U ||
        atomic_load_explicit(&b->sticky, memory_order_relaxed) != 0U)
        return NP04_INVALID;
    if (ex->gate->owner->state != TP_OFFLINE ||
        ex->gate->active_count != 0) return NP04_BLOCKED;
    /* No producer/consumer may exist yet. Immutable pointers thereafter. */
    atomic_init(&b->read, 0U);
    atomic_init(&b->write, 0U);
    atomic_init(&b->sticky, 0U);
    b->executor = ex;
    b->witness = witness;
    b->initialized = true;
    return NP04_OK;
}

np04_status np04_post(np04_bus *b, np04_event event) {
    if (!valid(b)) return NP04_INVALID;
    if (event.kind != NP04_JOINED && event.kind != NP04_QUIESCED &&
        event.kind != NP04_DEADLINE) {
        atomic_fetch_or_explicit(&b->sticky, NP04_FLAG_FAULT,
                                 memory_order_seq_cst);
        return NP04_INVALID;
    }
    if (event.ticket.epoch == 0 || event.ticket.serial == 0 ||
        event.ticket.owner_id == 0) {
        atomic_fetch_or_explicit(&b->sticky, NP04_FLAG_FAULT,
                                 memory_order_seq_cst);
        return NP04_INVALID;
    }
    if ((atomic_load_explicit(&b->sticky, memory_order_seq_cst) &
        (NP04_FLAG_FAULT | NP04_FLAG_OVERFLOW)) != 0U)
        return NP04_QUARANTINED;
    const unsigned write = atomic_load_explicit(&b->write, memory_order_relaxed);
    const unsigned read = atomic_load_explicit(&b->read, memory_order_acquire);
    if (write - read >= NP04_CAPACITY) {
        atomic_fetch_or_explicit(&b->sticky, NP04_FLAG_OVERFLOW,
                                 memory_order_seq_cst);
        return NP04_FULL;
    }
    b->events[write % NP04_CAPACITY] = event;
    atomic_store_explicit(&b->write, write + 1U, memory_order_release);
    return NP04_OK;
}

np04_status np04_signal_wifi_lost(np04_bus *b) {
    if (!valid(b)) return NP04_INVALID;
    atomic_fetch_or_explicit(&b->sticky, NP04_FLAG_WIFI_LOST,
                             memory_order_seq_cst);
    return NP04_OK;
}
np04_status np04_signal_fault(np04_bus *b) {
    if (!valid(b)) return NP04_INVALID;
    atomic_fetch_or_explicit(&b->sticky, NP04_FLAG_FAULT,
                             memory_order_seq_cst);
    return NP04_OK;
}

np04_status np04_owner_step(np04_bus *b) {
    if (!valid(b)) return NP04_INVALID;
    if (!owner_enter(b)) return NP04_QUARANTINED;
    if (sync_sticky(b) != NP04_OK) return owner_leave(b, NP04_QUARANTINED);

    const unsigned read = atomic_load_explicit(&b->read, memory_order_relaxed);
    const unsigned write = atomic_load_explicit(&b->write, memory_order_acquire);
    if (write == read) return owner_leave(b, NP04_EMPTY);
    const np04_event ev = b->events[read % NP04_CAPACITY];
    atomic_store_explicit(&b->read, read + 1U, memory_order_release);

    np04_status response = NP04_INVALID;
    if (ev.kind == NP04_DEADLINE) {
        const np02_status result = np02_deadline(b->executor->gate, ev.ticket);
        response = result == NP02_STALE ? NP04_STALE : NP04_QUARANTINED;
    } else {
        np04_proof (*probe)(void *, tp_ticket) =
            ev.kind == NP04_JOINED ? b->witness.worker_joined :
            ev.kind == NP04_QUIESCED ? b->witness.callbacks_quiesced : NULL;
        if (probe == NULL) response = fault(b);
        else {
            /* Do not invoke an untrusted mock for stale tickets. */
            bool found = false;
            for (unsigned i=0; i<TP_MAX_OPS; ++i) {
                const np03_slot *s = &b->executor->slots[i];
                if (s->phase != NP03_SLOT_FREE &&
                    s->ticket.epoch == ev.ticket.epoch &&
                    s->ticket.serial == ev.ticket.serial &&
                    s->ticket.owner_id == ev.ticket.owner_id) {
                    found = true;
                    break;
                }
            }
            if (!found) response = NP04_STALE;
            else {
                const np04_proof p = probe(b->witness.context, ev.ticket);
                if (p == NP04_PROOF_PENDING) response = NP04_WAIT;
                else if (p != NP04_PROOF_VERIFIED) response = fault(b);
                else {
                    const np03_status status = ev.kind == NP04_JOINED ?
                        np03_worker_joined(b->executor, ev.ticket, true) :
                        np03_callbacks_quiesced(b->executor, ev.ticket, true);
                    response = status == NP03_OK ? NP04_OK :
                        status == NP03_BLOCKED ? NP04_BLOCKED :
                        status == NP03_STALE ? NP04_STALE : fault(b);
                }
            }
        }
    }
    return owner_leave(b, response);
}

np04_status np04_owner_start(np04_bus *b, uint32_t owner_id,
                             bool external_effect, tp_ticket *out) {
    if (!valid(b) || out == NULL || owner_id == 0) return NP04_INVALID;
    if (!owner_enter(b)) return NP04_QUARANTINED;
    if (sync_sticky(b) != NP04_OK)
        return owner_leave(b, NP04_QUARANTINED);
    if (b->executor->gate->owner->state != TP_ONLINE)
        return owner_leave(b, NP04_BLOCKED);

    tp_ticket t = {0};
    const tp_result first = tp_start(b->executor->gate->owner, owner_id,
                                     external_effect, &t);
    if (first != TP_OK) return owner_leave(b, first == TP_BLOCKED ?
                                                       NP04_BLOCKED : NP04_QUARANTINED);
    if (np02_attach(b->executor->gate, t) != NP02_OK ||
        np03_bind(b->executor, t) != NP03_OK)
        return owner_leave(b, fault(b));

    /* The producer may have asserted loss since admission began. Since
     * the operation cannot safely run while draining, quarantine
     * instead of handing a partially admitted ticket to a caller. */
    if (atomic_load_explicit(&b->sticky, memory_order_seq_cst) != 0U)
        return owner_leave(b, fault(b));
    *out = t;
    return owner_leave(b, NP04_OK);
}

np04_status np04_owner_run(np04_bus *b, tp_ticket ticket,
                           const np03_http_backend *backend, void *context) {
    if (!valid(b)) return NP04_INVALID;
    if (!owner_enter(b)) return NP04_QUARANTINED;
    if (sync_sticky(b) != NP04_OK)
        return owner_leave(b, NP04_QUARANTINED);
    /* Running with previously lost Wi-Fi would quarantine. */
    if (b->executor->gate->owner->state != TP_ONLINE)
        return owner_leave(b, fault(b));

    const np03_status status = np03_run_once(b->executor, ticket, backend, context);
    if (status == NP03_STALE) return owner_leave(b, NP04_STALE);
    if (status == NP03_REJECT) return owner_leave(b, NP04_BLOCKED);
    if (status != NP03_AWAIT_EXTERNAL_PROOFS) return owner_leave(b, fault(b));
    return owner_leave(b, NP04_WAIT);
}

np04_status np04_owner_publish(np04_bus *b, tp_ticket ticket) {
    if (!valid(b)) return NP04_INVALID;
    if (!owner_enter(b)) return NP04_QUARANTINED;
    if (sync_sticky(b) != NP04_OK)
        return owner_leave(b, NP04_QUARANTINED);
    const np03_status result = np03_publish(b->executor, ticket);
    const np04_status translated = result == NP03_PUBLISHED ? NP04_PUBLISHED :
        result == NP03_DROPPED ? NP04_DROPPED :
        result == NP03_STALE ? NP04_STALE :
        result == NP03_WAIT ? NP04_WAIT :
        result == NP03_BLOCKED ? NP04_BLOCKED : NP04_QUARANTINED;
    return owner_leave(b, translated);
}
