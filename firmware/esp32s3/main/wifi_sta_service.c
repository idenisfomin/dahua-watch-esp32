#include "wifi_sta_service.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define WIFI_EVENTS_CAP 16U
#define WIFI_MAX_SSID_BYTES 32U
#define WIFI_MIN_PASSWORD_BYTES 8U
#define WIFI_MAX_PASSWORD_BYTES 63U

typedef enum {
    STA_EVT_STARTED,
    STA_EVT_STOPPED,
    STA_EVT_DISCONNECTED,
    STA_EVT_GOT_IPV4,
    STA_EVT_LOST_IPV4
} sta_event_kind_t;

typedef struct {
    sta_event_kind_t kind;
    bool address_changed;
} sta_event_t;

static struct {
    QueueHandle_t events;
    esp_netif_t *netif;
    esp_event_handler_instance_t wifi_handler;
    esp_event_handler_instance_t ip_got_handler;
    esp_event_handler_instance_t ip_lost_handler;
    wifi_link_sm_t link;
    wifi_sta_action_fn notify;
    void *notify_ctx;
    atomic_bool overflowed;
    atomic_bool accept_events;
    bool lifecycle_used; /* sticky once STA is published to SDK; no restart */
    bool connect_used; /* no source-correlated attempt ID exists in GOT_IP */
    bool driver_initialized;
    bool driver_started;
    bool attach_attempted;
    esp_err_t cleanup_error; /* sticky: a failed destructor may be partial */
    bool active;
    bool faulted; /* retained on failure; requires explicit reboot */
} service;

static uint64_t monotonic_ms(void)
{
    const int64_t us = esp_timer_get_time();
    return us > 0 ? (uint64_t)us / 1000U : 0U;
}

static void wipe(void *ptr, size_t n)
{
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    while (n--) *p++ = 0U;
}

static bool valid_ssid(const char *s, size_t *len)
{
    if (!s) return false;
    const size_t n = strnlen(s, WIFI_MAX_SSID_BYTES + 1U);
    if (!n || n > WIFI_MAX_SSID_BYTES) return false;
    *len = n;
    return true;
}

static bool valid_password(const char *s, size_t *len)
{
    if (!s) return false;
    const size_t n = strnlen(s, WIFI_MAX_PASSWORD_BYTES + 1U);
    if (n < WIFI_MIN_PASSWORD_BYTES || n > WIFI_MAX_PASSWORD_BYTES) return false;
    *len = n;
    return true;
}

/* Called on ESP-IDF event-loop task, NEVER performs Wi-Fi calls or RPC. */
static void on_driver_event(void *arg, esp_event_base_t base,
                            int32_t id, void *event_data)
{
    (void)arg;
    if (!atomic_load(&service.accept_events)) return;
    sta_event_t msg = {0};
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_STA_START: msg.kind = STA_EVT_STARTED; break;
        case WIFI_EVENT_STA_STOP: msg.kind = STA_EVT_STOPPED; break;
        case WIFI_EVENT_STA_DISCONNECTED: msg.kind = STA_EVT_DISCONNECTED; break;
        default: return;
        }
    } else if (base == IP_EVENT) {
        if (id == IP_EVENT_STA_GOT_IP) {
            if (!event_data) {
                atomic_store(&service.overflowed, true);
                return;
            }
            const ip_event_got_ip_t *got = (const ip_event_got_ip_t *)event_data;
            if (got->esp_netif != service.netif) return;
            msg.kind = STA_EVT_GOT_IPV4;
            msg.address_changed = got->ip_changed;
        } else if (id == IP_EVENT_STA_LOST_IP) {
            msg.kind = STA_EVT_LOST_IPV4;
        } else {
            return;
        }
    } else {
        return;
    }
    if (xQueueSend(service.events, &msg, 0) != pdPASS)
        atomic_store(&service.overflowed, true);
}

static void send_notice(wifi_link_action_t action)
{
    if (action != WIFI_LINK_NONE && service.notify)
        service.notify(action, service.notify_ctx);
}

esp_err_t wifi_sta_service_stop(void)
{
    if (service.cleanup_error != ESP_OK) return service.cleanup_error;
    if (!service.active && !service.driver_initialized && !service.events &&
        !service.netif)
        return ESP_OK;

    /* Stop receiving new events before deleting the queue. */
    service.active = false;
    if (service.lifecycle_used) service.faulted = true;
    atomic_store(&service.accept_events, false);
    wifi_link_action_t action = wifi_link_on_sta_stop(&service.link);
    if (action == WIFI_LINK_CLOSE_SOCKETS) send_notice(action);

    esp_err_t rc = ESP_OK;
    if (service.driver_started) {
        rc = esp_wifi_stop();
        if (rc != ESP_OK) goto quarantine;
        service.driver_started = false;
    }
    if (service.ip_lost_handler) {
        rc = esp_event_handler_instance_unregister(
            IP_EVENT, IP_EVENT_STA_LOST_IP, service.ip_lost_handler);
        if (rc != ESP_OK) goto quarantine;
        service.ip_lost_handler = NULL;
    }
    if (service.ip_got_handler) {
        rc = esp_event_handler_instance_unregister(
            IP_EVENT, IP_EVENT_STA_GOT_IP, service.ip_got_handler);
        if (rc != ESP_OK) goto quarantine;
        service.ip_got_handler = NULL;
    }
    if (service.wifi_handler) {
        rc = esp_event_handler_instance_unregister(
            WIFI_EVENT, ESP_EVENT_ANY_ID, service.wifi_handler);
        if (rc != ESP_OK) goto quarantine;
        service.wifi_handler = NULL;
    }
    /* Owner task only: successful unregister waits for an in-flight callback
     * under the IDF event-loop mutex. Do not free callback targets before it.
     * Attach publishes SDK static state even if driver allocation fails.
     */
    if (service.attach_attempted) {
        rc = esp_wifi_clear_default_wifi_driver_and_handlers(service.netif);
        if (rc != ESP_OK) goto quarantine;
        service.attach_attempted = false;
    }
    if (service.netif) {
        rc = esp_netif_dhcpc_stop(service.netif);
        if (rc != ESP_OK && rc != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED)
            goto quarantine;
    }
    if (service.driver_initialized) {
        rc = esp_wifi_deinit();
        if (rc != ESP_OK) goto quarantine;
        service.driver_initialized = false;
    }
    if (service.netif) {
        esp_netif_destroy(service.netif); /* void API: SDK limitation */
        service.netif = NULL;
    }
    if (service.events) {
        vQueueDelete(service.events);
        service.events = NULL;
    }
    service.notify = NULL;
    service.notify_ctx = NULL;
    return ESP_OK;
quarantine:
    /* Preserve handles and callback storage. No automatic reboot/retry and
     * no repeat of a potentially partially destructive SDK operation.
     */
    service.cleanup_error = rc;
    service.faulted = true;
    service.notify = NULL;
    service.notify_ctx = NULL;
    return rc;
}

esp_err_t wifi_sta_service_start_ram_only(const char *ssid,
                                           const char *password,
                                           bool require_pmf,
                                           wifi_sta_action_fn notify,
                                           void *notify_ctx)
{
    if (service.active || service.driver_initialized || service.events ||
        service.faulted || service.lifecycle_used) return ESP_ERR_INVALID_STATE;
    size_t ssid_len = 0U, password_len = 0U;
    if (!notify || !valid_ssid(ssid, &ssid_len) ||
        !valid_password(password, &password_len)) return ESP_ERR_INVALID_ARG;

    wifi_link_init(&service.link);
    atomic_init(&service.overflowed, false);
    atomic_init(&service.accept_events, false);
    service.notify = notify;
    service.notify_ctx = notify_ctx;
    service.events = xQueueCreate(WIFI_EVENTS_CAP, sizeof(sta_event_t));
    if (!service.events) {
        service.notify = NULL;
        service.notify_ctx = NULL;
        return ESP_ERR_NO_MEM;
    }

    /*
     * Follow the official ESP-IDF STA initialization order:
     * esp_netif_init -> event loop (caller), create netif, Wi-Fi init.
     * Avoid the convenience helper's assert/ESP_ERROR_CHECK. SDK internal
     * failure paths still exist: see docs/T201B_STA_INIT_RECOVERY.md.
     */
    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_WIFI_STA();
    service.netif = esp_netif_new(&netif_config);
    if (!service.netif) {
        (void)wifi_sta_service_stop();
        return ESP_ERR_NO_MEM;
    }
    /* Even a failed attach can publish SDK state. Never reopen this lifecycle. */
    service.lifecycle_used = true;
    service.attach_attempted = true;
    esp_err_t rc = esp_netif_attach_wifi_station(service.netif);
    if (rc != ESP_OK) goto fail;
    rc = esp_wifi_set_default_wifi_sta_handlers();
    if (rc != ESP_OK) goto fail;
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    init_config.nvs_enable = 0; /* also disable driver reads/writes of NVS */
    rc = esp_wifi_init(&init_config);
    if (rc != ESP_OK) {
        /* SDK returns the init error even if its internal rollback failed.
         * Public deinit cannot reliably clean this partial state. No retry.
         */
        service.faulted = true;
        goto fail;
    }
    service.driver_initialized = true;
    rc = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (rc != ESP_OK) goto fail;
    rc = esp_wifi_set_mode(WIFI_MODE_STA);
    if (rc != ESP_OK) goto fail;

    wifi_config_t cfg = {0};
    memcpy(cfg.sta.ssid, ssid, ssid_len);
    memcpy(cfg.sta.password, password, password_len);
    cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    cfg.sta.pmf_cfg.capable = true;
    cfg.sta.pmf_cfg.required = require_pmf;
    rc = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    wipe(&cfg, sizeof(cfg));
    if (rc != ESP_OK) goto fail;

    rc = esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, on_driver_event, NULL, &service.wifi_handler);
    if (rc != ESP_OK) goto fail;
    rc = esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, on_driver_event, NULL, &service.ip_got_handler);
    if (rc != ESP_OK) goto fail;
    rc = esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_LOST_IP, on_driver_event, NULL, &service.ip_lost_handler);
    if (rc != ESP_OK) goto fail;

    service.active = true;
    atomic_store(&service.accept_events, true);
    service.driver_started = true; /* stop even after partial start error */
    rc = esp_wifi_start();
    if (rc != ESP_OK) goto fail;
    return ESP_OK;
fail:
    (void)wifi_sta_service_stop();
    return rc;
}

esp_err_t wifi_sta_service_pump(void)
{
    if (!service.active) return ESP_ERR_INVALID_STATE;
    if (atomic_exchange(&service.overflowed, false)) goto fault;
    sta_event_t msg;
    for (unsigned i = 0U; i < WIFI_EVENTS_CAP &&
                          xQueueReceive(service.events, &msg, 0) == pdPASS; ++i) {
        wifi_link_action_t action = WIFI_LINK_NONE;
        const uint64_t now = monotonic_ms();
        switch (msg.kind) {
        case STA_EVT_STARTED:
            wifi_link_on_sta_start(&service.link, now);
            break;
        case STA_EVT_STOPPED:
            action = wifi_link_on_sta_stop(&service.link);
            send_notice(action);
            goto fault; /* unexpected stop; require explicit recovery */
        case STA_EVT_DISCONNECTED:
            action = wifi_link_on_sta_disconnected(&service.link, now);
            send_notice(action);
            break;
        case STA_EVT_GOT_IPV4:
            action = wifi_link_on_ipv4_ready(
                &service.link, now, msg.address_changed);
            send_notice(action);
            if (action == WIFI_LINK_DISCONNECT &&
                esp_wifi_disconnect() != ESP_OK) goto fault;
            break;
        case STA_EVT_LOST_IPV4:
            action = wifi_link_on_ipv4_lost(&service.link, now);
            send_notice(action);
            if (action == WIFI_LINK_RESET_LINK &&
                esp_wifi_disconnect() != ESP_OK) goto fault;
            break;
        default:
            goto fault;
        }
        if (atomic_exchange(&service.overflowed, false)) goto fault;
    }

    wifi_link_action_t action = wifi_link_poll(&service.link, monotonic_ms());
    if (action == WIFI_LINK_CONNECT) {
        /* A callback-time generation would relabel old events as new. Keep
         * the backoff policy, but fail closed before any second attempt. */
        if (service.connect_used) goto fault;
        service.connect_used = true;
        if (esp_wifi_connect() != ESP_OK)
            wifi_link_on_connect_call_error(&service.link, monotonic_ms());
    } else if (action == WIFI_LINK_DISCONNECT) {
        if (esp_wifi_disconnect() != ESP_OK) goto fault;
    } else if (action != WIFI_LINK_NONE) {
        goto fault;
    }
    return ESP_OK;
fault:
    service.faulted = true;
    (void)wifi_sta_service_stop();
    return ESP_FAIL;
}

bool wifi_sta_service_has_ip(void)
{
    return service.active && wifi_link_has_ip(&service.link) &&
           !atomic_load(&service.overflowed);
}

bool wifi_sta_service_faulted(void)
{
    return service.faulted;
}

esp_err_t wifi_sta_service_cleanup_error(void)
{
    return service.cleanup_error;
}
