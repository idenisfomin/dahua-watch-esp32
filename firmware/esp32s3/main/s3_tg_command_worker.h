#ifndef S3_TG_COMMAND_WORKER_H
#define S3_TG_COMMAND_WORKER_H

#include <stdbool.h>
#include <stdint.h>

#include "s3_tg_commands.h"
#include "s3_telegram_delivery.h"

/* Invoked only for an AUTHORIZED private /pause request. Must be idempotent.
 * Return true ONLY after deletion is suspended and the suspension is
 * durably recorded. A RAM-only mock cannot satisfy production requirements.
 */
typedef bool (*s3_tg_cmd_durable_pause_fn)(void *ctx);

/* Persist a monotonically increasing processed update ID. Callback must
 * return true ONLY after authenticated durable commit, suitable for the
 * next getUpdates(offset=committed+1) acknowledgement. */
typedef bool (*s3_tg_cmd_commit_fn)(void *ctx,uint64_t update_id);

/*
 * Owner-thread-only, bounded single-batch dispatch.
 * No implicit retry: stops on first failed sendMessage verified ACK,
 * missing/non-durable safety suspension, or failed cursor commit.
 * Calls s3_tg_send_once (existing strict Bot API ACK validator).
 *
 * Alerts and Dahua poll remain independent. Never arms, resumes, whitelists,
 * or deletes any Dahua account. No network unless injected post callback.
 *
 * last_committed MUST be loaded from authenticated persistent storage.
 * Host fixtures may simulate it; no real persistent backend exists.
 */
bool s3_tg_cmd_process_batch(
    const s3_tg_command_batch_t *batch,
    const s3_tg_command_view_t *view,
    s3_tg_command_owner_t owner,
    const char *bot_token, const char *owner_chat_id,
    s3_tg_post_fn post,void *post_ctx,
    s3_tg_cmd_durable_pause_fn pause,void *pause_ctx,
    s3_tg_cmd_commit_fn commit,void *commit_ctx,
    s3_tg_buffers_t *buffers,
    uint64_t *last_committed);

#endif
