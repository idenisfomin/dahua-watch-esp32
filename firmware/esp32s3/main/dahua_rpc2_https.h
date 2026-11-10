#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "dahua_rpc2_client.h"

/*
 * HTTPS-only ESP-IDF 5.5.6 RPC2 transport. NOT called from app_main.
 * The caller must supply a pinned/trusted CA PEM and a host whose
 * certificate hostname matches. No HTTP fallback is possible.
 * Hostname and CA lifetime must cover dahua_rpc2_read_users_once().
 */
typedef struct {
    const char *host;
    uint16_t port;
    const char *ca_pem;
} dahua_rpc2_https_config_t;

bool dahua_rpc2_https_send(void *context, bool login_endpoint,
                          const char *request, size_t request_len,
                          char *response, size_t capacity,
                          size_t *response_len);
