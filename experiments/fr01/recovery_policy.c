#include "recovery_policy.h"
#include <limits.h>

static fr01_action offline(fr01_policy *p)
{
    p->state = FR01_SAFE_OFFLINE;
    p->call_confirmed = p->link_seen = p->ip_seen = false;
    return FR01_NONE;
}
static bool deadline(fr01_policy *p, uint64_t now, uint64_t delay)
{
    if (now > UINT64_MAX - delay) {
        offline(p);
        return false;
    }
    p->due_ms = now + delay;
    return true;
}
static bool active(const fr01_policy *p)
{
    return p->state == FR01_CONNECTING || p->state == FR01_IP_UNVERIFIED;
}
static fr01_action recover(fr01_policy *p, uint64_t now)
{
    p->call_confirmed = p->link_seen = p->ip_seen = false;
    if (p->reserved >= FR01_MAX_ATTEMPTS) return offline(p);
    p->state = FR01_RECOVERING;
    deadline(p, now, FR01_DRAIN_TIMEOUT_MS);
    return FR01_NONE;
}
fr01_action fr01_policy_init(fr01_policy *p, fr01_ledger ledger,
                            uint64_t now, uint32_t sample)
{
    if (!p) return FR01_NONE;
    if (p->initialized) return offline(p);
    p->initialized = true;
    p->last_ms = now;
    offline(p);
    if (!ledger.trusted || ledger.consumed >= FR01_MAX_ATTEMPTS) return FR01_NONE;
    p->reserved = ledger.consumed + 1U;
    const uint32_t base = 5000U << ledger.consumed;
    p->delay_ms = base + sample % (base / 4U + 1U);
    p->state = FR01_RESERVE;
    if (!deadline(p, now, FR01_PERSIST_TIMEOUT_MS)) return FR01_NONE;
    return FR01_PERSIST;
}
fr01_action fr01_policy_step(fr01_policy *p, fr01_event event, uint64_t now)
{
    if (!p) return FR01_NONE;
    if (!p->initialized) { p->initialized = true; return offline(p); }
    if (now < p->last_ms ||
        (unsigned)event > FR01_MARKER_ACK) return offline(p);
    p->last_ms = now;
    if (p->state == FR01_SAFE_OFFLINE) return FR01_NONE;
    if (event == FR01_CRITICAL_ERROR || event == FR01_STOP ||
        event == FR01_AUTH_FAILURE || event == FR01_PERSIST_ERROR ||
        event == FR01_CONNECT_ERROR || event == FR01_DRAIN_ERROR)
        return offline(p);
    /* Deadline is an owner processing deadline, NOT producer time. */
    if (p->state == FR01_RESERVE && now >= p->due_ms) return offline(p);
    if (active(p) && now >= p->due_ms) return recover(p, now);
    if (p->state == FR01_RECOVERING && now >= p->due_ms) return offline(p);
    if (p->state == FR01_REBOOT_REQUESTED) return FR01_NONE;
    /* Loss while waiting must not allow a new attempt in this same boot. */
    if (event == FR01_LOST_IP || event == FR01_DISCONNECTED || event == FR01_NO_AP) {
        if (active(p)) return recover(p, now);
        if (p->state != FR01_RECOVERING) return offline(p);
        return FR01_NONE;
    }
    switch (p->state) {
    case FR01_RESERVE:
        if (event == FR01_PERSIST_OK) {
            p->state = FR01_RETRY_WAIT;
            deadline(p, now, p->delay_ms);
        } else if (event == FR01_CONNECTED || event == FR01_GOT_IP) {
            return offline(p);
        }
        break;
    case FR01_RETRY_WAIT:
        if (event == FR01_CONNECTED || event == FR01_GOT_IP) return offline(p);
        if (event == FR01_TICK && now >= p->due_ms) {
            p->state = FR01_CONNECTING;
            if (deadline(p, now, FR01_IP_TIMEOUT_MS)) return FR01_CONNECT;
        }
        break;
    case FR01_CONNECTING:
    case FR01_IP_UNVERIFIED:
        if (event == FR01_CONNECT_OK) p->call_confirmed = true;
        if (event == FR01_CONNECTED || event == FR01_GOT_IP) {
            if (!p->call_confirmed) return offline(p);
            p->state = FR01_IP_UNVERIFIED;
            if (event == FR01_CONNECTED) p->link_seen = true;
            if (event == FR01_GOT_IP) p->ip_seen = true;
        }
        break;
    case FR01_RECOVERING:
        if (event == FR01_DRAIN_OK) {
            p->state = FR01_REBOOT_REQUESTED;
            return FR01_REBOOT;
        }
        break;
    default:
        return offline(p);
    }
    return FR01_NONE;
}
