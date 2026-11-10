#ifndef NP03_MOCK_ESP_HTTP_CLIENT_H
#define NP03_MOCK_ESP_HTTP_CLIENT_H

/* Only the actual v5.5.6 API fields invoked by sdk_http_port.c. This file
 * NEVER enters an ESP-IDF target. Target build uses official SDK header. */
#include <stdbool.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
typedef void *esp_http_client_handle_t;
typedef enum {
    HTTP_TRANSPORT_UNKNOWN = 0,
    HTTP_TRANSPORT_OVER_TCP,
    HTTP_TRANSPORT_OVER_SSL
} esp_http_client_transport_t;
typedef struct {
    const char *url;
    const char *cert_pem;
    esp_http_client_transport_t transport_type;
    bool skip_cert_common_name_check;
    const char *common_name;
    bool is_async;
    void *event_handler;
    bool disable_auto_redirect;
    int max_authorization_retries;
    bool keep_alive_enable;
    int timeout_ms;
    esp_err_t (*crt_bundle_attach)(void *);
} esp_http_client_config_t;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config);
esp_err_t esp_http_client_perform(esp_http_client_handle_t handle);
esp_err_t esp_http_client_close(esp_http_client_handle_t handle);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t handle);
#endif
