#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "wifi_link_state.h"

/*
 * ESP-IDF v5.5.6 STA adapter. Single owner task only.
 * NOT started from app_main; requires prior initialization of esp_netif
 * and default esp_event loop by the application owner.
 * T-201-D containment: one published lifecycle and one connect call per boot.
 * Retry deadlines enter FAULTED; successful stop also forbids restart.
 * Recovery requires a controlled full reboot, never a service reset.
 * Exclusive ownership from boot of the Wi-Fi driver/default STA is required;
 * no earlier STA use or external WIFI/IP event producers are permitted; the
 * caller must keep the global event loop and lwIP alive through cleanup.
 * No service API may be called from event callbacks or notification callbacks.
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

/* Owner task only. On cleanup failure, remaining resources are quarantined,
 * FAULTED is sticky, and repeated stop returns the same error without retry.
 * No automatic reboot is performed. Successful stop is idempotent, but
 * FAULTED remains set after a published lifecycle even when cleanup succeeds.
 */
esp_err_t wifi_sta_service_stop(void);
/* Separate from the original start error; ESP_OK means no reported cleanup
 * failure, not proof of SDK-internal rollback or void destroy success.
 */
esp_err_t wifi_sta_service_cleanup_error(void);

bool wifi_sta_service_has_ip(void);
bool wifi_sta_service_faulted(void);
