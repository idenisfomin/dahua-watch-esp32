#pragma once
#include <stdbool.h>
#include "esp_err.h"
typedef struct {int dhcp_client;} esp_netif_config_t;
#define ESP_NETIF_DEFAULT_WIFI_STA() ((esp_netif_config_t){1})
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED 0x500
#define ESP_ERR_ESP_NETIF_IF_NOT_READY 0x501
typedef struct esp_netif {int dummy;} esp_netif_t;
esp_netif_t *esp_netif_new(const esp_netif_config_t *);
void esp_netif_destroy(esp_netif_t *);
esp_err_t esp_netif_dhcpc_stop(esp_netif_t *);
typedef struct {esp_netif_t *esp_netif;bool ip_changed;} ip_event_got_ip_t;
#define IP_EVENT_STA_GOT_IP 7
#define IP_EVENT_STA_LOST_IP 8
