#include "mpsc_owner.h"

#include <stddef.h>

static bool valid(const np05_mailbox *m) {
    return m != NULL && m->initialized && m->spsc != NULL
        && m->spsc->initialized && m->spsc->executor != NULL
        && m->queue.send_zero_wait != NULL && m->queue.recv_zero_wait != NULL;
}
static np05_status fail(np05_mailbox *m) {
    atomic_fetch_or_explicit(&m->sticky,NP05_STICKY_FAULT,
                             memory_order_seq_cst);
    (void)np04_signal_fault(m->spsc);
    (void)np02_global_fault(m->spsc->executor->gate);
    return NP05_QUARANTINED;
}
static np05_status synchronize(np05_mailbox *m) {
    const unsigned s = atomic_load_explicit(&m->sticky, memory_order_seq_cst);
    if ((s & (NP05_STICKY_OVERFLOW | NP05_STICKY_FAULT)) != 0U)
        return fail(m);
    if ((s & NP05_STICKY_WIFI) != 0U &&
        np04_signal_wifi_lost(m->spsc) != NP04_OK) return fail(m);
    if (m->spsc->executor->gate->owner->state == TP_QUARANTINED)
        return NP05_QUARANTINED;
    return NP05_OK;
}
static bool enter(np05_mailbox *m) {
    if (m->owner_busy) {
        atomic_fetch_or_explicit(&m->sticky,NP05_STICKY_FAULT,
                                 memory_order_seq_cst);
        (void)fail(m);
        return false;
    }
    m->owner_busy = true;
    return true;
}
static np05_status leave(np05_mailbox *m, np05_status result) {
    np05_status final = result;
    /* Keep owner_busy set while checking witnesses and sticky flags:
     * synchronous reentry from an unexpected callback must fail closed. */
    if (synchronize(m) == NP05_QUARANTINED) {
        final = NP05_QUARANTINED;
    } else if ((atomic_load_explicit(&m->sticky, memory_order_seq_cst) &
                NP05_STICKY_WIFI) != 0U) {
        /* Forwarding WIFI_LOST to NP04 is insufficient. Process the stop
         * BEFORE returning from a completed owner operation. It cannot
         * interrupt an in-progress blocking TLS or HTTP call. */
        const np04_status step = np04_owner_step(m->spsc);
        if (step != NP04_EMPTY && step != NP04_OK)
            final = fail(m);
    }
    if (synchronize(m) == NP05_QUARANTINED)
        final = NP05_QUARANTINED;
    m->owner_busy = false;
    return final;
}

np05_status np05_init(np05_mailbox *m, np04_bus *spsc,
                       np05_queue_backend backend) {
    if (m == NULL || spsc == NULL || !spsc->initialized ||
        spsc->executor == NULL || backend.send_zero_wait == NULL ||
        backend.recv_zero_wait == NULL) return NP05_INVALID;
    if (m->initialized) return NP05_BLOCKED;
    if (m->spsc != NULL || m->owner_busy ||
        atomic_load_explicit(&m->sticky,memory_order_relaxed) != 0U)
        return NP05_INVALID;
    if (spsc->executor->gate->owner->state != TP_OFFLINE)
        return NP05_BLOCKED;
    atomic_init(&m->sticky,0U);
    m->spsc=spsc;
    m->queue=backend;
    m->initialized=true;
    return NP05_OK;
}

np05_status np05_post(np05_mailbox *m, np04_event event) {
    if (!valid(m)) return NP05_INVALID;
    if (event.kind != NP04_JOINED && event.kind != NP04_QUIESCED &&
        event.kind != NP04_DEADLINE) {
        atomic_fetch_or_explicit(&m->sticky, NP05_STICKY_FAULT,
                                 memory_order_seq_cst);
        return NP05_INVALID;
    }
    if (event.ticket.epoch == 0U || event.ticket.serial == 0U ||
        event.ticket.owner_id == 0U) {
        atomic_fetch_or_explicit(&m->sticky, NP05_STICKY_FAULT,
                                 memory_order_seq_cst);
        return NP05_INVALID;
    }
    if ((atomic_load_explicit(&m->sticky,memory_order_seq_cst) &
        (NP05_STICKY_OVERFLOW | NP05_STICKY_FAULT)) != 0U)
        return NP05_QUARANTINED;
    const np05_send_result sent=m->queue.send_zero_wait(m->queue.context,&event);
    if (sent == NP05_SEND_OK) return NP05_OK;
    const unsigned flag=sent == NP05_SEND_FULL ?
        NP05_STICKY_OVERFLOW : NP05_STICKY_FAULT;
    atomic_fetch_or_explicit(&m->sticky,flag,memory_order_seq_cst);
    return sent == NP05_SEND_FULL ? NP05_FULL : NP05_QUARANTINED;
}

np05_status np05_signal_wifi_lost(np05_mailbox *m) {
    if (!valid(m)) return NP05_INVALID;
    atomic_fetch_or_explicit(&m->sticky,NP05_STICKY_WIFI,
                             memory_order_seq_cst);
    return NP05_OK;
}
np05_status np05_signal_fault(np05_mailbox *m) {
    if (!valid(m)) return NP05_INVALID;
    atomic_fetch_or_explicit(&m->sticky,NP05_STICKY_FAULT,
                             memory_order_seq_cst);
    return NP05_OK;
}

static np05_status translate(np04_status r) {
    switch (r) {
    case NP04_OK: return NP05_OK;
    case NP04_EMPTY: return NP05_EMPTY;
    case NP04_WAIT: return NP05_WAIT;
    case NP04_STALE: return NP05_STALE;
    case NP04_BLOCKED: return NP05_BLOCKED;
    case NP04_PUBLISHED: return NP05_PUBLISHED;
    case NP04_DROPPED: return NP05_DROPPED;
    default: return NP05_QUARANTINED;
    }
}

np05_status np05_owner_pump(np05_mailbox *m) {
    if (!valid(m)) return NP05_INVALID;
    if (!enter(m)) return NP05_QUARANTINED;
    if (synchronize(m) != NP05_OK) return leave(m,NP05_QUARANTINED);
    np04_event ev={0};
    const np05_recv_result received=m->queue.recv_zero_wait(m->queue.context,&ev);
    if (received == NP05_RECV_FAULT) return leave(m,fail(m));
    if (received == NP05_RECV_EMPTY) {
        /* Apply out-of-band WIFI_LOST even when queue has no work. */
        np04_status step=np04_owner_step(m->spsc);
        if (step == NP04_QUARANTINED) return leave(m,fail(m));
        return leave(m,NP05_EMPTY);
    }
    if (received != NP05_RECV_OK) return leave(m,fail(m));
    if (synchronize(m) != NP05_OK) return leave(m,NP05_QUARANTINED);
    if (np04_post(m->spsc,ev) != NP04_OK) return leave(m,fail(m));
    const np04_status step=np04_owner_step(m->spsc);
    if (step == NP04_QUARANTINED) return leave(m,fail(m));
    return leave(m,translate(step));
}

np05_status np05_owner_start(np05_mailbox *m, uint32_t owner_id,
                              bool external_effect, tp_ticket *out) {
    if (!valid(m) || out == NULL) return NP05_INVALID;
    if (!enter(m)) return NP05_QUARANTINED;
    if (synchronize(m) != NP05_OK) return leave(m,NP05_QUARANTINED);
    tp_ticket provisional = {0};
    const np04_status r=np04_owner_start(m->spsc,owner_id,external_effect,
                                         &provisional);
    /* Do not publish a provisional ticket before the final sticky check.
     * This does NOT make admission atomic against real Wi-Fi task races. */
    if (r == NP04_OK &&
        atomic_load_explicit(&m->sticky, memory_order_seq_cst) != 0U)
        return leave(m,fail(m));
    const np05_status final = leave(m,translate(r));
    if (final == NP05_OK) *out = provisional;
    return final;
}
np05_status np05_owner_run(np05_mailbox *m, tp_ticket ticket,
                           const np03_http_backend *backend, void *context) {
    if (!valid(m)) return NP05_INVALID;
    if (!enter(m)) return NP05_QUARANTINED;
    if (synchronize(m) != NP05_OK) return leave(m,NP05_QUARANTINED);
    const np04_status r=np04_owner_run(m->spsc,ticket,backend,context);
    return leave(m,translate(r));
}
np05_status np05_owner_publish(np05_mailbox *m, tp_ticket ticket) {
    if (!valid(m)) return NP05_INVALID;
    if (!enter(m)) return NP05_QUARANTINED;
    if (synchronize(m) != NP05_OK) return leave(m,NP05_QUARANTINED);
    const np04_status r=np04_owner_publish(m->spsc,ticket);
    return leave(m,translate(r));
}
