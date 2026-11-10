#ifndef S3_TELEGRAM_DELIVERY_H
#define S3_TELEGRAM_DELIVERY_H

#include "s3_account_monitor.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define S3_TG_TEXT_MAX_BYTES 512U
#define S3_TG_TOKEN_MAX_BYTES 128U
#define S3_TG_REQUEST_CAP 3200U
#define S3_TG_RESPONSE_CAP 1536U

typedef bool (*s3_tg_post_fn)(
    void *context, const char *token,
    const char *json, size_t json_len,
    char *response, size_t response_cap, size_t *response_len);

typedef struct {
    char request[S3_TG_REQUEST_CAP];
    char response[S3_TG_RESPONSE_CAP];
} s3_tg_buffers_t;

/* These routines never print, persist or copy bot tokens into payloads.
 * Caller owns buffers (allocate statically), secrets and network lifetime. */
bool s3_tg_valid_token(const char *token);
bool s3_tg_valid_numeric_chat(const char *chat_id, int64_t *value);

/* Encode bounded UTF-8 plaintext; no parse_mode. */
bool s3_tg_build_message(const char *chat_id, const char *text,
                         char *out, size_t capacity, size_t *written);

/* HTTP status/complete TLS validation is the injected transport's job.
 * This verifies the full JSON Bot API envelope and target chat ID. */
bool s3_tg_response_ok(const char *json, size_t n, int64_t requested_chat);

/* No internal retry; true only when POST and strict reply both succeed. */
bool s3_tg_send_once(s3_tg_post_fn post, void *transport_ctx,
                     const char *token, const char *chat_id,
                     const char *text, s3_tg_buffers_t *buffers);

/* One S3-M1 event; ONLY true verified response invokes its ACK.
 * owner task only. False leaves the identical pending event and baseline.
 * WARNING: RAM-only state is not persistent across ESP32 power loss. */
bool s3_tg_deliver_pending(s3_account_monitor_t *monitor,
                           s3_tg_post_fn post, void *transport_ctx,
                           const char *token, const char *chat_id,
                           s3_tg_buffers_t *buffers);
#endif
