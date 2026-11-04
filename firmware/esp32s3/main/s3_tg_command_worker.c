#include "s3_tg_command_worker.h"

#include <stdio.h>
#include <string.h>

static void wipe(void *v,size_t n)
{
    volatile unsigned char *p=v;
    while (n--) *p++=0U;
}

bool s3_tg_cmd_process_batch(
    const s3_tg_command_batch_t *batch,
    const s3_tg_command_view_t *view,
    s3_tg_command_owner_t owner,
    const char *bot_token,const char *owner_chat_id,
    s3_tg_post_fn post,void *post_ctx,
    s3_tg_cmd_durable_pause_fn pause,void *pause_ctx,
    s3_tg_cmd_commit_fn commit,void *commit_ctx,
    s3_tg_buffers_t *buffers,uint64_t *last_committed)
{
    int64_t parsed_chat=0;
    if (!batch || batch->count>S3_TG_CMD_MAX_BATCH ||
        !view || !post || !commit || !buffers || !last_committed ||
        !s3_tg_valid_token(bot_token) ||
        !s3_tg_valid_numeric_chat(owner_chat_id,&parsed_chat) ||
        parsed_chat!=owner.owner_private_chat_id ||
        owner.owner_user_id<=0 ||
        *last_committed==0U) return false;

    for (size_t i=0;i<batch->count;++i) {
        const s3_tg_command_item_t item=batch->updates[i];
        if (item.update_id<=*last_committed ||
            item.kind>S3_TG_CMD_UNKNOWN) return false;

        if (item.kind!=S3_TG_CMD_IGNORE) {
            char reply[S3_TG_CMD_MAX_REPLY]={0};
            bool ready=false;
            if (item.kind==S3_TG_CMD_PAUSE_REQUEST) {
                /* No success response before a REAL durable fail-safe pause.
                 * No callback -> blocked, no cursor ACK. */
                if (!pause || !pause(pause_ctx)) {
                    wipe(reply,sizeof(reply));
                    return false;
                }
                const int n=snprintf(reply,sizeof(reply),
                    "Запрос /pause выполнен: удаление приостановлено. "
                    "Возобновление требует защищённой настройки.");
                ready=n>0 && (size_t)n<sizeof(reply);
            } else {
                ready=s3_tg_commands_format_reply(
                    item.kind,view,reply,sizeof(reply));
            }
            if (!ready || !s3_tg_send_once(post,post_ctx,
                                           bot_token,owner_chat_id,
                                           reply,buffers)) {
                wipe(reply,sizeof(reply));
                return false;
            }
            wipe(reply,sizeof(reply));
        }

        /* After a verified sendMessage ACK (or inert IGNORED event), commit
         * BEFORE next getUpdates with higher offset. If commit fails,
         * duplicate informational replies are possible, but no dangerous
         * operation is repeated; /pause must be idempotent by contract. */
        if (!commit(commit_ctx,item.update_id)) return false;
        *last_committed=item.update_id;
    }
    return true;
}
