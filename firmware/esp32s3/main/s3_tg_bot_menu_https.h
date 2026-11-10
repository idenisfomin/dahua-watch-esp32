#ifndef S3_TG_BOT_MENU_HTTPS_H
#define S3_TG_BOT_MENU_HTTPS_H

#include <stdbool.h>
#include <stddef.h>

/* Offline compile-only fixed setMyCommands endpoint. Uses exactly
 * s3_tg_post_fn signature, not a user-supplied path/host. Do not call
 * unless a trusted owner explicitly approved a one-time menu update.
 */
bool s3_tg_bot_menu_https_post(void *unused,const char *token,
                               const char *json,size_t json_len,
                               char *reply,size_t cap,size_t *reply_len);
#endif
