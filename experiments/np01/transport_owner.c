#include "transport_owner.h"

#include <limits.h>
#include <stddef.h>

static bool valid(const tp_owner *o) {
    return o != NULL && o->initialized;
}

static bool same_ticket(tp_ticket a, tp_ticket b) {
    return a.epoch == b.epoch && a.serial == b.serial
        && a.owner_id == b.owner_id;
}

static tp_slot *lookup(tp_owner *o, tp_ticket ticket) {
    if (!valid(o)) return NULL;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (o->slots[i].live && same_ticket(o->slots[i].ticket, ticket)) {
            return &o->slots[i];
        }
    }
    return NULL;
}

tp_result tp_init(tp_owner *o) {
    if (o == NULL) return TP_INVALID;
    if (o->initialized) return TP_BLOCKED;
    if (o->state != TP_OFFLINE || o->epoch != 0 ||
        o->serial != 0 || o->active_count != 0) return TP_INVALID;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (o->slots[i].live || o->slots[i].cancel_issued)
            return TP_INVALID;
    }
    *o = (tp_owner){0};
    o->state = TP_OFFLINE;
    o->initialized = true;
    return TP_OK;
}

tp_result tp_activate(tp_owner *o, bool verified_ready) {
    if (!valid(o)) return TP_INVALID;
    if (o->state == TP_QUARANTINED) return TP_QUARANTINED_RESULT;
    if (o->state != TP_OFFLINE || !verified_ready || o->active_count != 0) {
        return TP_BLOCKED;
    }
    if (o->epoch == UINT64_MAX) {
        o->state = TP_QUARANTINED;
        return TP_QUARANTINED_RESULT;
    }
    ++o->epoch;
    o->state = TP_ONLINE;
    return TP_OK;
}

tp_result tp_start(tp_owner *o, uint32_t owner_id,
                   bool external_effect, tp_ticket *out) {
    if (!valid(o) || out == NULL || owner_id == 0) return TP_INVALID;
    if (o->state == TP_QUARANTINED) return TP_QUARANTINED_RESULT;
    if (o->state != TP_ONLINE) return TP_BLOCKED;
    tp_slot *available = NULL;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (!o->slots[i].live) {
            available = &o->slots[i];
            break;
        }
    }
    if (available == NULL) return TP_BLOCKED;
    if (o->serial == UINT64_MAX || o->active_count >= TP_MAX_OPS) {
        o->state = TP_QUARANTINED;
        return TP_QUARANTINED_RESULT;
    }
    tp_ticket ticket = {o->epoch, ++o->serial, owner_id};
    *available = (tp_slot){0};
    available->ticket = ticket;
    available->live = true;
    available->external_effect = external_effect;
    ++o->active_count;
    *out = ticket;
    return TP_OK;
}

bool tp_can_send(const tp_owner *o, tp_ticket ticket) {
    if (!valid(o) || o->state != TP_ONLINE) return false;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (o->slots[i].live && same_ticket(o->slots[i].ticket, ticket)) {
            return true;
        }
    }
    return false;
}

tp_result tp_wifi_lost(tp_owner *o) {
    if (!valid(o)) return TP_INVALID;
    if (o->state == TP_QUARANTINED) return TP_QUARANTINED_RESULT;
    if (o->state == TP_DRAINING) return TP_BLOCKED;
    if (o->state == TP_OFFLINE) return TP_OK;
    o->state = o->active_count > 0 ? TP_DRAINING : TP_OFFLINE;
    return TP_OK;
}

tp_result tp_take_cancel(tp_owner *o, tp_ticket *out) {
    if (!valid(o) || out == NULL) return TP_INVALID;
    if (o->state == TP_QUARANTINED) return TP_QUARANTINED_RESULT;
    if (o->state != TP_DRAINING) return TP_BLOCKED;
    for (unsigned i = 0; i < TP_MAX_OPS; ++i) {
        if (o->slots[i].live && !o->slots[i].cancel_issued) {
            o->slots[i].cancel_issued = true;
            *out = o->slots[i].ticket;
            return TP_OK;
        }
    }
    return TP_EMPTY;
}

tp_result tp_finish(tp_owner *o, tp_ticket ticket,
                    tp_outcome outcome, bool retired) {
    if (!valid(o)) return TP_INVALID;
    if (o->state == TP_QUARANTINED) return TP_QUARANTINED_RESULT;
    tp_slot *slot = lookup(o, ticket);
    if (slot == NULL) return TP_STALE;
    if (!retired || (outcome != TP_KNOWN_SUCCESS &&
                     outcome != TP_KNOWN_NO_EFFECT) ||
        o->active_count == 0 ||
        (o->state != TP_ONLINE && o->state != TP_DRAINING)) {
        o->state = TP_QUARANTINED;
        return TP_QUARANTINED_RESULT;
    }
    const bool draining = o->state == TP_DRAINING;
    *slot = (tp_slot){0};
    --o->active_count;
    if (draining && o->active_count == 0) o->state = TP_OFFLINE;
    return draining ? TP_DROPPED : TP_ACCEPTED;
}

static tp_result quarantine_if_live(tp_owner *o, tp_ticket ticket) {
    if (!valid(o)) return TP_INVALID;
    if (o->state == TP_QUARANTINED) return TP_QUARANTINED_RESULT;
    if (lookup(o, ticket) == NULL) return TP_STALE;
    o->state = TP_QUARANTINED;
    return TP_QUARANTINED_RESULT;
}

tp_result tp_timeout(tp_owner *o, tp_ticket ticket) {
    return quarantine_if_live(o, ticket);
}

tp_result tp_cancel_failed(tp_owner *o, tp_ticket ticket) {
    return quarantine_if_live(o, ticket);
}
