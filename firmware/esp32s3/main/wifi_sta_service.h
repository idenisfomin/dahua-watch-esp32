#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "wifi_link_state.h"

/*
 * ESP-IDF v5.5.6 STA adapter. Single owner task only.
 * NOT started from app_main; requires prior initialization of esp_netif
 * and default esp_event loop by the application owner.
 *
 * The notification callback is mandatory and must at least invalidate all
 * Dahua/Telegram sockets on CLOSE_SOCKETS, IP_CHANGED or RESET_LINK.
 * Do not initiate network calls synchronously from this callback.
 * Credentials must come from an approved volatile, authenticated
 * provisioning path. This adapter never persists them in NVS/Flash.
 * When the owner releases its buffers it must zero them itself.
 */
typedef void (*wifi_sta_action_fn)(wifi_link_action_t action, void *context);

esp_err_t wifi_sta_service_start_ram_only(const char *ssid,
                                           const char *password,
                                           bool require_pmf,
                                           wifi_sta_action_fn callback,
                                           void *callback_context);

/* Must be called frequently from one dedicated owner task (not event task).
 * Processes max 16 events and one state-machine tick, never sleeps.
 * Fatal queue overflow or driver failure -> stop/cleanup and error.
 */
esp_err_t wifi_sta_service_pump(void);

/* May be called from the same owner task; releases Wi-Fi driver resources. */
esp_err_t wifi_sta_service_stop(void);

bool wifi_sta_service_has_ip(void);
bool wifi_sta_service_faulted(void);
