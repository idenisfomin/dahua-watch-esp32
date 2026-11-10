#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
typedef void *esp_http_client_handle_t;
typedef enum {HTTP_TRANSPORT_UNKNOWN=0,HTTP_TRANSPORT_OVER_TCP=1,
              HTTP_TRANSPORT_OVER_SSL=2} esp_http_client_transport_t;
typedef struct {
    const char *host;
    int port;
    const char *path;
    esp_http_client_transport_t transport_type;
    int method;
    int timeout_ms;
    bool disable_auto_redirect;
    int max_authorization_retries;
    int buffer_size;
    int buffer_size_tx;
    bool keep_alive_enable;
    bool skip_cert_common_name_check;
    esp_err_t (*crt_bundle_attach)(void*);
} esp_http_client_config_t;
#define HTTP_METHOD_GET 0
#define HTTP_METHOD_POST 1
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t,const char *,const char *);
esp_err_t esp_http_client_open(esp_http_client_handle_t,int);
int esp_http_client_write(esp_http_client_handle_t,const char *,int);
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t);
int esp_http_client_read(esp_http_client_handle_t,char *,int);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
esp_err_t esp_http_client_close(esp_http_client_handle_t);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t);
