#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Pure offline deterministic STA state machine. Does not access hardware. */
typedef enum {
    WIFI_LINK_DISABLED = 0,
    WIFI_LINK_WAITING,
    WIFI_LINK_CONNECTING,
    WIFI_LINK_ONLINE
} wifi_link_state_t;

typedef enum {
    WIFI_LINK_NONE = 0,
    WIFI_LINK_CONNECT,
    WIFI_LINK_DISCONNECT,
    WIFI_LINK_CLOSE_SOCKETS,
    WIFI_LINK_IP_READY,
    WIFI_LINK_IP_CHANGED,
    WIFI_LINK_RESET_LINK /* discard sockets AND disconnect driver */
} wifi_link_action_t;

typedef struct {
    wifi_link_state_t state;
    uint32_t consecutive_failures; /* saturated at 5 */
    uint64_t retry_due_ms;
    uint64_t attempt_due_ms;
    uint64_t attempts;
    uint64_t clock_last_ms;
} wifi_link_sm_t;

#define WIFI_LINK_IP_WAIT_TIMEOUT_MS UINT64_C(30000)

void wifi_link_init(wifi_link_sm_t *sm);
void wifi_link_on_sta_start(wifi_link_sm_t *sm, uint64_t now_ms);
wifi_link_action_t wifi_link_poll(wifi_link_sm_t *sm, uint64_t now_ms);
void wifi_link_on_connect_call_error(wifi_link_sm_t *sm, uint64_t now_ms);
wifi_link_action_t wifi_link_on_sta_disconnected(wifi_link_sm_t *sm,
                                                  uint64_t now_ms);
wifi_link_action_t wifi_link_on_ipv4_ready(wifi_link_sm_t *sm,
                                            uint64_t now_ms,
                                            bool address_changed);
wifi_link_action_t wifi_link_on_ipv4_lost(wifi_link_sm_t *sm,
                                           uint64_t now_ms);
wifi_link_action_t wifi_link_on_sta_stop(wifi_link_sm_t *sm);
bool wifi_link_has_ip(const wifi_link_sm_t *sm);
