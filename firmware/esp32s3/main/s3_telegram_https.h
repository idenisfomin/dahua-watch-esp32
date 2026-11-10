#ifndef S3_TELEGRAM_HTTPS_H
#define S3_TELEGRAM_HTTPS_H

#include <stdbool.h>
#include <stddef.h>

/* Use as s3_tg_post_fn. Only compiled; not called by current app_main.
 * Never log token, path, request or response. The token is in the HTTPS
 * request path by Telegram Bot API design; avoid SDK verbose logs.
 * Platform owner MUST handle clock, network admission and cancellation.
 * No internal retries. */
bool s3_tg_https_post(void *unused, const char *token,
                      const char *json, size_t json_len,
                      char *response, size_t capacity, size_t *response_len);
#endif
