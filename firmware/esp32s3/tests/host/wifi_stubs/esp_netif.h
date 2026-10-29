#pragma once
#include <stdbool.h>
typedef struct esp_netif {int dummy;} esp_netif_t;
typedef struct {esp_netif_t *esp_netif;bool ip_changed;} ip_event_got_ip_t;
#define IP_EVENT_STA_GOT_IP 7
#define IP_EVENT_STA_LOST_IP 8
