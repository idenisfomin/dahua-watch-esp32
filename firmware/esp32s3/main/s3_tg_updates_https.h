#ifndef S3_TG_UPDATES_HTTPS_H
#define S3_TG_UPDATES_HTTPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * ESP-IDF 5.5.6 compile-only HTTPS Telegram getUpdates adapter.
 * Requires a VERIFIED persistent last-confirmed update ID (>0).
 *
 * WARNING: Sending offset=N+1 acknowledges ALL updates <=N to Telegram.
 * Never use an offset computed from RAM-only observed IDs, unverified
 * sendMessage ACK or an uncommitted action. This module cannot prove that
 * its caller has fulfilled these requirements. No app_main integration.
 *
 * Uses fixed api.telegram.org, strict CA bundle+host validation, no HTTP
 * fallback/redirect, bounded short polling and no internal retry.
 */
bool s3_tg_updates_https_get(const char *bot_token,
                             uint64_t last_durable_update_id,
                             char *response, size_t response_capacity,
                             size_t *response_length);

#endif
