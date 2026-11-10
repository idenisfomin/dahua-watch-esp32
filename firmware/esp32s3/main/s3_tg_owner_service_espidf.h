#ifndef S3_TG_OWNER_SERVICE_ESPIDF_H
#define S3_TG_OWNER_SERVICE_ESPIDF_H

#include "esp_err.h"

#include "s3_tg_owner_loop.h"
#include "s3_tg_secure_cursor.h"

/*
 * Compile-only production wiring to pinned ESP-IDF v5.5.6 adapters.
 * No global task is created, no Wi-Fi is started, no secret is loaded,
 * no NVS is initialized and NO user/Telegram action is performed by init.
 *
 * A verified external network-owner must provide network_epoch and
 * own/retire all TLS sockets when Wi-Fi is revoked. Existing Wi-Fi GOT_IP
 * or has_ip() alone is NOT sufficient. Not called from app_main.
 */
typedef struct {
    s3_tg_command_owner_t owner;
    s3_tg_cursor_binding_t cursor_binding;
    const char *volatile_bot_token;
    const char *volatile_private_chat_id;
    s3_tg_owner_net_fn network_epoch;
    void *network_context;
    s3_tg_owner_view_fn read_view;
    void *view_context;
    s3_tg_cmd_durable_pause_fn durable_pause;
    void *pause_context;
} s3_tg_service_config_t;

typedef struct {
    s3_tg_owner_loop_t owner;
    s3_tg_service_config_t config;
    s3_tg_owner_workspace_t *workspace;
    bool ready;
} s3_tg_service_t;

/* Requires pre-existing valid encrypted NVS cursor record.
 * Current S3 sdkconfig lacks hardware protection: returns
 * ESP_ERR_NOT_SUPPORTED, without opening NVS or Telegram network. */
esp_err_t s3_tg_service_prepare(s3_tg_service_t *service,
                                 const s3_tg_service_config_t *config,
                                 s3_tg_owner_workspace_t *workspace);

s3_tg_owner_result_t s3_tg_service_poll_once(s3_tg_service_t *service,
                                               uint64_t monotonic_ms);

/* Does not free caller-owned secret or terminate network sockets.
 * External owner must retire them and wipe provisioning-owned token. */
void s3_tg_service_stop(s3_tg_service_t *service);

#endif
