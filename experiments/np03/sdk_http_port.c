#include "sdk_http_port.h"

#include "esp_http_client.h"
#include <stddef.h>
#include <string.h>

/* This checks only syntactic hardening flags, not true server identity,
 * clock, trust-anchor authenticity or TLS execution. No live invocation. */
static void *sdk_init(void *context) {
    const esp_http_client_config_t *cfg = (const esp_http_client_config_t *)context;
    if (cfg == NULL || cfg->url == NULL ||
        strncmp(cfg->url, "https://", sizeof("https://")-1U) != 0 ||
        cfg->url[sizeof("https://")-1U] == '\0' ||
        (cfg->transport_type != HTTP_TRANSPORT_UNKNOWN &&
         cfg->transport_type != HTTP_TRANSPORT_OVER_SSL) ||
        (cfg->cert_pem == NULL && cfg->crt_bundle_attach == NULL) ||
        cfg->skip_cert_common_name_check || cfg->common_name != NULL ||
        cfg->is_async || cfg->event_handler != NULL ||
        !cfg->disable_auto_redirect ||
        cfg->max_authorization_retries != -1 ||
        cfg->keep_alive_enable ||
        cfg->timeout_ms <= 0 || cfg->timeout_ms > 10000) {
        return NULL;
    }
    return esp_http_client_init(cfg);
}
static int sdk_perform(void *context, void *handle) {
    (void)context;
    return esp_http_client_perform((esp_http_client_handle_t)handle);
}
static tp_outcome sdk_classify(void *context, void *handle) {
    (void)context; (void)handle;
    /* Do NOT infer remote effect from ESP_OK/HTTP 200. */
    return TP_AMBIGUOUS;
}
static int sdk_close(void *context, void *handle) {
    (void)context;
    return esp_http_client_close((esp_http_client_handle_t)handle);
}
static int sdk_cleanup(void *context, void *handle) {
    (void)context;
    return esp_http_client_cleanup((esp_http_client_handle_t)handle);
}

const np03_http_backend *np03_sdk_http_backend(void) {
    static const np03_http_backend backend = {
        .init = sdk_init,
        .perform = sdk_perform,
        .classify = sdk_classify,
        .close = sdk_close,
        .cleanup = sdk_cleanup
    };
    return &backend;
}
