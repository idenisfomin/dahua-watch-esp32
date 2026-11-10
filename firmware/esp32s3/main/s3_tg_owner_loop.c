#include "s3_tg_owner_loop.h"

#include <string.h>

#define S3_TG_OWNER_IDLE_POLL_MS UINT64_C(2000)
#define S3_TG_OWNER_MAX_WAIT_MS UINT64_C(60000)

typedef struct {
    const s3_tg_owner_loop_t *owner;
    uint64_t epoch;
    bool net_revoked;
    bool commit_failed;
    bool pause_failed;
} guarded_t;

static void wipe(void *addr,size_t bytes)
{
    volatile unsigned char *p=addr;
    while (bytes--) *p++=0U;
}
static bool fresh(guarded_t *guard)
{
    uint64_t observed=0U;
    if (!guard->owner->config.network(guard->owner->config.context,&observed) ||
        observed==0U || observed!=guard->epoch) {
        guard->net_revoked=true;
        return false;
    }
    return true;
}
static bool guarded_post(void *opaque,const char *token,const char *payload,
                         size_t payload_len,char *reply,size_t reply_cap,
                         size_t *reply_len)
{
    guarded_t *guard=opaque;
    if (!fresh(guard)) return false;
    const bool sent=guard->owner->config.post(
        guard->owner->config.context,token,payload,payload_len,
        reply,reply_cap,reply_len);
    return fresh(guard) && sent;
}
static bool guarded_commit(void *opaque,uint64_t update_id)
{
    guarded_t *guard=opaque;
    if (!fresh(guard)) return false;
    if (!guard->owner->config.commit_cursor(
        guard->owner->config.context,update_id)) {
        guard->commit_failed=true;
        return false;
    }
    /* Network may be revoked during persistence; an already-durable
     * commit remains valid. Readback and future epoch are checked outside. */
    return true;
}
static bool guarded_pause(void *opaque)
{
    guarded_t *guard=opaque;
    if (!fresh(guard)) return false;
    if (!guard->owner->config.durable_pause ||
        !guard->owner->config.durable_pause(guard->owner->config.context)) {
        guard->pause_failed=true;
        return false;
    }
    return true;
}
static void wipe_workspace(s3_tg_owner_loop_t *ctx)
{
    if (ctx && ctx->workspace) wipe(ctx->workspace,sizeof(*ctx->workspace));
}
void s3_tg_owner_loop_fault(s3_tg_owner_loop_t *ctx)
{
    if (!ctx) return;
    ctx->blocked=true;
    wipe_workspace(ctx);
}
static s3_tg_owner_result_t blocked(s3_tg_owner_loop_t *ctx)
{
    s3_tg_owner_loop_fault(ctx);
    return S3_TG_OWNER_FAULT;
}
static bool deadline(s3_tg_owner_loop_t *ctx,
                     uint64_t now_ms,uint64_t wait_ms)
{
    if (now_ms>UINT64_MAX-wait_ms) return false;
    ctx->next_due_ms=now_ms+wait_ms;
    return true;
}
static s3_tg_owner_result_t retry(s3_tg_owner_loop_t *ctx,uint64_t now_ms)
{
    uint64_t delay=UINT64_C(5000);
    const unsigned failures=ctx->consecutive_failures;
    for (unsigned i=0;i<failures && delay<S3_TG_OWNER_MAX_WAIT_MS;++i)
        delay=delay>S3_TG_OWNER_MAX_WAIT_MS/2U
            ? S3_TG_OWNER_MAX_WAIT_MS : delay*2U;
    if (ctx->consecutive_failures<UINT8_MAX) ++ctx->consecutive_failures;
    wipe_workspace(ctx);
    return deadline(ctx,now_ms,delay)
        ? S3_TG_OWNER_WAIT : blocked(ctx);
}

bool s3_tg_owner_loop_init(s3_tg_owner_loop_t *ctx,
                           const s3_tg_owner_config_t *config,
                           s3_tg_owner_workspace_t *workspace)
{
    if (!ctx) return false;
    memset(ctx,0,sizeof(*ctx));
    if (!config || !workspace || !config->network || !config->fetch ||
        !config->post || !config->read_cursor || !config->commit_cursor ||
        !config->read_view || !config->token || !config->chat_id ||
        !s3_tg_valid_token(config->token) ||
        config->owner.owner_user_id<=0 || config->owner.owner_private_chat_id<=0)
        return false;
    int64_t parsed_chat=0;
    if (!s3_tg_valid_numeric_chat(config->chat_id,&parsed_chat) ||
        parsed_chat!=config->owner.owner_private_chat_id) return false;
    ctx->config=*config; /* borrowed token pointer, not token contents */
    ctx->workspace=workspace;
    wipe_workspace(ctx);
    ctx->initialized=true;
    return true;
}

s3_tg_owner_result_t s3_tg_owner_loop_tick(s3_tg_owner_loop_t *ctx,
                                            uint64_t monotonic_now_ms)
{
    if (!ctx || !ctx->initialized) return S3_TG_OWNER_UNCONFIGURED;
    if (ctx->blocked) return S3_TG_OWNER_FAULT;
    if (ctx->clock_seen && monotonic_now_ms<ctx->last_now_ms)
        return blocked(ctx);
    ctx->clock_seen=true;
    ctx->last_now_ms=monotonic_now_ms;
    if (monotonic_now_ms<ctx->next_due_ms) return S3_TG_OWNER_WAIT;

    uint64_t epoch=0U;
    if (!ctx->config.network(ctx->config.context,&epoch) || epoch==0U)
        return retry(ctx,monotonic_now_ms);

    uint64_t cursor=0U;
    if (!ctx->config.read_cursor(ctx->config.context,&cursor) ||
        cursor==0U || cursor>S3_TG_OWNER_MAX_CURSOR)
        return blocked(ctx);

    guarded_t guard={.owner=ctx,.epoch=epoch};
    if (!fresh(&guard)) return retry(ctx,monotonic_now_ms);

    size_t n=0U;
    if (!ctx->config.fetch(ctx->config.context,ctx->config.token,cursor,
                           ctx->workspace->inbound,
                           sizeof(ctx->workspace->inbound),&n)) {
        return retry(ctx,monotonic_now_ms);
    }
    if (n==0U || n>sizeof(ctx->workspace->inbound))
        return blocked(ctx);
    if (!fresh(&guard)) return retry(ctx,monotonic_now_ms);

    if (!s3_tg_commands_decode(ctx->workspace->inbound,n,
                               ctx->config.owner,cursor,
                               &ctx->workspace->batch))
        return blocked(ctx);

    s3_tg_command_view_t view={0};
    if (!ctx->config.read_view(ctx->config.context,&view))
        return blocked(ctx);
    if (!fresh(&guard)) return retry(ctx,monotonic_now_ms);

    const bool processed=s3_tg_cmd_process_batch(
        &ctx->workspace->batch,&view,ctx->config.owner,
        ctx->config.token,ctx->config.chat_id,
        guarded_post,&guard,
        guarded_pause,&guard,
        guarded_commit,&guard,
        &ctx->workspace->outbound,&cursor);

    if (!processed) {
        if (guard.commit_failed || guard.pause_failed)
            return blocked(ctx);
        return retry(ctx,monotonic_now_ms);
    }
    uint64_t readback=0U;
    if (!ctx->config.read_cursor(ctx->config.context,&readback) ||
        readback!=cursor) return blocked(ctx);

    /* Successful operations are known to be durably committed, so network
     * epoch change after readback can retry safely, never skip persisted ID. */
    if (!fresh(&guard)) return retry(ctx,monotonic_now_ms);

    const bool had_updates=ctx->workspace->batch.count!=0U;
    ctx->consecutive_failures=0U;
    wipe_workspace(ctx);
    if (!deadline(ctx,monotonic_now_ms,S3_TG_OWNER_IDLE_POLL_MS))
        return blocked(ctx);
    return had_updates?S3_TG_OWNER_PROCESSED:S3_TG_OWNER_IDLE;
}
