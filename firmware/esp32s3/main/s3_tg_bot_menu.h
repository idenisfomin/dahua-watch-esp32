#ifndef S3_TG_BOT_MENU_H
#define S3_TG_BOT_MENU_H

#include <stdbool.h>
#include <stddef.h>

#include "s3_telegram_delivery.h"

#define S3_TG_MENU_REQUEST_CAP 1024U
#define S3_TG_MENU_RESPONSE_CAP 512U

/* Build scoped setMyCommands payload for the already-provisioned private
 * owner chat. Does not configure menu by itself; requires one explicit
 * owner-authorized network action. No /arm, /delete, /resume, or /allow.
 */
bool s3_tg_menu_build(const char *private_chat_id,
                      char *out,size_t capacity,size_t *written);

/* Validate strict Telegram Bot API response {"ok":true,"result":true}
 * without accepting duplicate fields, trailers or partial payload.
 */
bool s3_tg_menu_response_ok(const char *json,size_t length);

/* Uses injected TLS-only POST to setMyCommands endpoint. No retry.
 * Never log token, request URI, or response body. Test fixture callback
 * does not prove real Telegram acceptance.
 */
bool s3_tg_menu_set_once(s3_tg_post_fn post,void *post_ctx,
                         const char *token,const char *owner_chat_id);

#endif
