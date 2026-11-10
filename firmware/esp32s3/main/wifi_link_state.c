#include "wifi_link_state.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "wifi_retry.h"

static uint64_t add_saturated(uint64_t a, uint64_t b)
{
    return b > UINT64_MAX - a ? UINT64_MAX : a + b;
}
static uint64_t monotonic(wifi_link_sm_t *sm, uint64_t now)
{
    if (now < sm->clock_last_ms) return sm->clock_last_ms;
    sm->clock_last_ms = now;
    return now;
}
static void retry(wifi_link_sm_t *sm, uint64_t now)
{
    if (sm->consecutive_failures < 5U) ++sm->consecutive_failures;
    sm->retry_due_ms = add_saturated(now,
                      wifi_retry_delay_ms(sm->consecutive_failures));
    sm->attempt_due_ms = 0U;
    sm->state = WIFI_LINK_WAITING;
}
void wifi_link_init(wifi_link_sm_t *sm)
{
    if (sm) memset(sm, 0, sizeof(*sm));
}
void wifi_link_on_sta_start(wifi_link_sm_t *sm, uint64_t now_ms)
{
    if (!sm || sm->state != WIFI_LINK_DISABLED) return;
    const uint64_t now = monotonic(sm, now_ms);
    sm->consecutive_failures = 0U;
    sm->retry_due_ms = now;
    sm->state = WIFI_LINK_WAITING;
}
wifi_link_action_t wifi_link_poll(wifi_link_sm_t *sm, uint64_t now_ms)
{
    if (!sm || sm->state == WIFI_LINK_DISABLED) return WIFI_LINK_NONE;
    const uint64_t now = monotonic(sm, now_ms);
    if (sm->state == WIFI_LINK_WAITING && now >= sm->retry_due_ms) {
        sm->state = WIFI_LINK_CONNECTING;
        sm->attempt_due_ms = add_saturated(now, WIFI_LINK_IP_WAIT_TIMEOUT_MS);
        if (sm->attempts < UINT64_MAX) ++sm->attempts;
        return WIFI_LINK_CONNECT;
    }
    if (sm->state == WIFI_LINK_CONNECTING && now >= sm->attempt_due_ms) {
        retry(sm, now);
        return WIFI_LINK_DISCONNECT;
    }
    return WIFI_LINK_NONE;
}
void wifi_link_on_connect_call_error(wifi_link_sm_t *sm, uint64_t now_ms)
{
    if (!sm || sm->state != WIFI_LINK_CONNECTING) return;
    retry(sm, monotonic(sm, now_ms));
}
wifi_link_action_t wifi_link_on_sta_disconnected(wifi_link_sm_t *sm,
                                                  uint64_t now_ms)
{
    if (!sm || sm->state == WIFI_LINK_DISABLED ||
        sm->state == WIFI_LINK_WAITING) return WIFI_LINK_NONE;
    const bool was_online = sm->state == WIFI_LINK_ONLINE;
    retry(sm, monotonic(sm, now_ms));
    return was_online ? WIFI_LINK_CLOSE_SOCKETS : WIFI_LINK_NONE;
}
wifi_link_action_t wifi_link_on_ipv4_ready(wifi_link_sm_t *sm,
                                            uint64_t now_ms,
                                            bool address_changed)
{
    if (!sm || (sm->state != WIFI_LINK_CONNECTING &&
                sm->state != WIFI_LINK_ONLINE)) return WIFI_LINK_NONE;
    const uint64_t now = monotonic(sm, now_ms);
    if (sm->state == WIFI_LINK_CONNECTING) {
        if (now >= sm->attempt_due_ms) {
            retry(sm, now);
            return WIFI_LINK_DISCONNECT;
        }
        sm->state = WIFI_LINK_ONLINE;
        sm->consecutive_failures = 0U;
        sm->attempt_due_ms = 0U;
        sm->retry_due_ms = 0U;
        return WIFI_LINK_IP_READY;
    }
    return address_changed ? WIFI_LINK_IP_CHANGED : WIFI_LINK_NONE;
}
wifi_link_action_t wifi_link_on_ipv4_lost(wifi_link_sm_t *sm,
                                           uint64_t now_ms)
{
    if (!sm || sm->state != WIFI_LINK_ONLINE) return WIFI_LINK_NONE;
    retry(sm, monotonic(sm, now_ms));
    return WIFI_LINK_RESET_LINK;
}

wifi_link_action_t wifi_link_on_sta_stop(wifi_link_sm_t *sm)
{
    if (!sm) return WIFI_LINK_NONE;
    const bool had_ip = sm->state == WIFI_LINK_ONLINE;
    wifi_link_init(sm);
    return had_ip ? WIFI_LINK_CLOSE_SOCKETS : WIFI_LINK_NONE;
}
bool wifi_link_has_ip(const wifi_link_sm_t *sm)
{
    return sm && sm->state == WIFI_LINK_ONLINE;
}
