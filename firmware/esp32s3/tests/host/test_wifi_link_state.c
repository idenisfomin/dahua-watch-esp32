#include "wifi_link_state.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void start_ip_change_stop(void)
{
    wifi_link_sm_t s;
    memset(&s, 0xa5, sizeof(s));
    wifi_link_init(&s);
    assert(s.state == WIFI_LINK_DISABLED && !wifi_link_has_ip(&s));
    assert(wifi_link_poll(&s, 0) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(&s, 10, false) == WIFI_LINK_NONE);
    wifi_link_on_sta_start(&s, 100);
    wifi_link_on_sta_start(&s, 200); /* duplicate ignored */
    assert(s.state == WIFI_LINK_WAITING);
    assert(wifi_link_poll(&s, 100) == WIFI_LINK_CONNECT);
    assert(s.attempts == 1U);
    assert(wifi_link_poll(&s, 99) == WIFI_LINK_NONE); /* clock goes backward */
    assert(!wifi_link_has_ip(&s));
    assert(wifi_link_on_ipv4_ready(&s, 150, false) == WIFI_LINK_IP_READY);
    assert(wifi_link_has_ip(&s));
    assert(wifi_link_on_ipv4_ready(&s, 151, false) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(&s, 152, true) == WIFI_LINK_IP_CHANGED);
    assert(s.consecutive_failures == 0);
    assert(wifi_link_on_sta_stop(&s) == WIFI_LINK_CLOSE_SOCKETS);
    assert(wifi_link_on_sta_disconnected(&s, 400) == WIFI_LINK_NONE);
    assert(!wifi_link_has_ip(&s) && s.state == WIFI_LINK_DISABLED);
    puts("WIFI_SM_START_IP_CHANGE_STOP_PASS");
}
static void exponential_backoff(void)
{
    wifi_link_sm_t s;
    wifi_link_init(&s);
    wifi_link_on_sta_start(&s, 0);
    const uint32_t delay[] = {1000, 2000, 4000, 8000, 300000, 300000};
    uint64_t now = 0;
    for (size_t i = 0; i < sizeof(delay)/sizeof(delay[0]); ++i) {
        assert(wifi_link_poll(&s, now) == WIFI_LINK_CONNECT);
        assert(wifi_link_on_sta_disconnected(&s, now + 20) == WIFI_LINK_NONE);
        uint64_t due = now + 20 + delay[i];
        assert(s.retry_due_ms == due);
        assert(s.consecutive_failures == (i < 4 ? (uint32_t)i+1U : 5U));
        assert(wifi_link_on_sta_disconnected(&s, now + 40) == WIFI_LINK_NONE);
        assert(s.retry_due_ms == due);
        assert(wifi_link_poll(&s, due - 1) == WIFI_LINK_NONE);
        now = due;
    }
    assert(wifi_link_poll(&s, now) == WIFI_LINK_CONNECT);
    assert(s.attempts == 7U);
    assert(wifi_link_on_ipv4_ready(&s, now + 100, false) == WIFI_LINK_IP_READY);
    assert(s.consecutive_failures == 0);
    assert(wifi_link_on_sta_disconnected(&s, now + 101) == WIFI_LINK_CLOSE_SOCKETS);
    assert(s.retry_due_ms == now + 1101);
    assert(!wifi_link_has_ip(&s));
    puts("WIFI_SM_BACKOFF_DUPLICATES_RECOVERY_PASS");
}
static void deadline_and_stale_ip(void)
{
    wifi_link_sm_t s;
    wifi_link_init(&s);
    wifi_link_on_sta_start(&s, 1000);
    assert(wifi_link_poll(&s, 1000) == WIFI_LINK_CONNECT);
    assert(wifi_link_poll(&s, 30999) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, 31000) == WIFI_LINK_DISCONNECT);
    assert(s.retry_due_ms == 32000);
    assert(wifi_link_on_sta_disconnected(&s, 31000) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(&s, 31100, false) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, 32000) == WIFI_LINK_CONNECT);
    assert(wifi_link_on_ipv4_ready(&s, 62000, false) == WIFI_LINK_DISCONNECT);
    assert(s.consecutive_failures == 2);
    assert(wifi_link_poll(&s, 62001) == WIFI_LINK_NONE);
    puts("WIFI_SM_DHCP_TIMEOUT_AND_STALE_EVENTS_PASS");
}
static void sync_connect_error(void)
{
    wifi_link_sm_t s;
    wifi_link_init(&s);
    wifi_link_on_sta_start(&s, 50);
    wifi_link_on_connect_call_error(&s, 51);
    assert(wifi_link_poll(&s, 50) == WIFI_LINK_CONNECT);
    wifi_link_on_connect_call_error(&s, 55);
    assert(s.retry_due_ms == 1055);
    wifi_link_on_connect_call_error(&s, 56);
    assert(s.retry_due_ms == 1055);
    assert(wifi_link_poll(&s, 1055) == WIFI_LINK_CONNECT);
    assert(wifi_link_on_sta_stop(&s) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, 2000) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(&s, 2001, false) == WIFI_LINK_NONE);
    puts("WIFI_SM_CONNECT_ERROR_AND_STOP_PASS");
}
static void lost_ip_before_wifi_disconnection(void)
{
    wifi_link_sm_t s;
    wifi_link_init(&s);
    wifi_link_on_sta_start(&s, 0);
    assert(wifi_link_on_ipv4_lost(&s, 0) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, 0) == WIFI_LINK_CONNECT);
    assert(wifi_link_on_ipv4_lost(&s, 10) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(&s, 100, false) == WIFI_LINK_IP_READY);
    assert(wifi_link_has_ip(&s));
    assert(wifi_link_on_ipv4_lost(&s, 150) == WIFI_LINK_RESET_LINK);
    assert(!wifi_link_has_ip(&s));
    assert(s.retry_due_ms == 1150);
    assert(wifi_link_on_sta_disconnected(&s, 160) == WIFI_LINK_NONE);
    assert(s.retry_due_ms == 1150);
    assert(wifi_link_on_ipv4_lost(&s, 180) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(&s, 200, false) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, 1149) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, 1150) == WIFI_LINK_CONNECT);
    puts("WIFI_SM_IP_LOST_WITHOUT_WIFI_DISCONNECT_PASS");
}
static void overflow_null(void)
{
    wifi_link_sm_t s;
    wifi_link_init(&s);
    wifi_link_on_sta_start(&s, UINT64_MAX-500U);
    assert(wifi_link_poll(&s, UINT64_MAX-500U) == WIFI_LINK_CONNECT);
    assert(s.attempt_due_ms == UINT64_MAX);
    assert(wifi_link_on_sta_disconnected(&s, UINT64_MAX-400U) == WIFI_LINK_NONE);
    assert(s.retry_due_ms == UINT64_MAX);
    assert(wifi_link_poll(&s, UINT64_MAX-1U) == WIFI_LINK_NONE);
    assert(wifi_link_poll(&s, UINT64_MAX) == WIFI_LINK_CONNECT);
    wifi_link_init(NULL);
    wifi_link_on_sta_start(NULL, 0);
    assert(wifi_link_poll(NULL, 0) == WIFI_LINK_NONE);
    assert(wifi_link_on_sta_disconnected(NULL, 0) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_ready(NULL, 0, false) == WIFI_LINK_NONE);
    assert(wifi_link_on_ipv4_lost(NULL, 0) == WIFI_LINK_NONE);
    assert(wifi_link_on_sta_stop(NULL) == WIFI_LINK_NONE);
    assert(!wifi_link_has_ip(NULL));
    puts("WIFI_SM_CLOCK_OVERFLOW_AND_NULL_PASS");
}
/* Deterministic model-based event sequencing; checks invariants for
   20000 operations across stop/start, IP loss and stale events. */
static void sequence_invariants(void)
{
    wifi_link_sm_t s;
    wifi_link_init(&s);
    uint32_t seed=UINT32_C(0x13579bdf);
    uint64_t now=0U;
    for (unsigned i=0; i<20000U; ++i) {
        seed ^= seed << 13U;
        seed ^= seed >> 17U;
        seed ^= seed << 5U;
        now += (uint64_t)(seed % 67000U);
        const wifi_link_state_t old=s.state;
        wifi_link_action_t a=WIFI_LINK_NONE;
        switch (seed % 7U) {
        case 0: wifi_link_on_sta_start(&s,now); break;
        case 1: a=wifi_link_poll(&s,now); break;
        case 2: wifi_link_on_connect_call_error(&s,now); break;
        case 3: a=wifi_link_on_sta_disconnected(&s,now); break;
        case 4: a=wifi_link_on_ipv4_ready(&s,now,(seed & 64U)!=0U); break;
        case 5: a=wifi_link_on_ipv4_lost(&s,now); break;
        default: a=wifi_link_on_sta_stop(&s); break;
        }
        assert(s.state<=WIFI_LINK_ONLINE);
        assert(s.consecutive_failures<=5U);
        assert(wifi_link_has_ip(&s)==(s.state==WIFI_LINK_ONLINE));
        switch(a) {
        case WIFI_LINK_NONE: break;
        case WIFI_LINK_CONNECT:
            assert(old==WIFI_LINK_WAITING&&s.state==WIFI_LINK_CONNECTING);
            break;
        case WIFI_LINK_DISCONNECT:
            assert(old==WIFI_LINK_CONNECTING&&s.state==WIFI_LINK_WAITING);
            break;
        case WIFI_LINK_CLOSE_SOCKETS:
            assert(old==WIFI_LINK_ONLINE);
            assert(s.state==WIFI_LINK_WAITING||s.state==WIFI_LINK_DISABLED);
            break;
        case WIFI_LINK_IP_READY:
            assert(old==WIFI_LINK_CONNECTING&&s.state==WIFI_LINK_ONLINE);
            break;
        case WIFI_LINK_IP_CHANGED:
            assert(old==WIFI_LINK_ONLINE&&s.state==WIFI_LINK_ONLINE);
            break;
        case WIFI_LINK_RESET_LINK:
            assert(old==WIFI_LINK_ONLINE&&s.state==WIFI_LINK_WAITING);
            break;
        default: assert(!"unknown action");
        }
    }
    puts("WIFI_SM_20000_EVENT_SEQUENCE_INVARIANTS_PASS");
}

int main(void)
{
    sequence_invariants();
    start_ip_change_stop();
    exponential_backoff();
    deadline_and_stale_ip();
    sync_connect_error();
    lost_ip_before_wifi_disconnection();
    overflow_null();
    puts("WIFI_LINK_SM_HOST_TESTS_PASS");
}
