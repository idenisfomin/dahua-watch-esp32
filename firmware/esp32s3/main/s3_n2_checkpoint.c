#include "s3_n2_checkpoint.h"

#include <limits.h>
#include <string.h>

static void erase_scratch(s3_n2_checkpoint_t *ctx)
{
    if(!ctx || !ctx->scratch) return;
    volatile unsigned char *p=(volatile unsigned char *)ctx->scratch;
    for(size_t i=0;i<sizeof(*ctx->scratch);++i) p[i]=0;
}

static bool nul_within(const char *s,size_t n)
{
    return s && memchr(s,0,n)!=NULL;
}

/* Shape checks protect array indexing on a recovered untrusted blob.
 * These are NOT cryptographic authentication/integrity verification. */
static bool snapshot_shape(const users_snapshot_t *s,bool must_be_complete)
{
    if(!s || s->count>DAHUA_MAX_USERS) return false;
    if(must_be_complete && (s->validated_complete!=1 || s->count==0))
        return false;
    for(size_t i=0;i<s->count;++i) {
        if(!nul_within(s->users[i].name,sizeof(s->users[i].name)) ||
           s->users[i].name[0]==0 ||
           !nul_within(s->users[i].group,sizeof(s->users[i].group)))
            return false;
    }
    return true;
}

static bool monitor_shape(const s3_account_monitor_t *s)
{
    if(!s || !s->initialized || s->blocked || !s->next_token ||
       s->pending_count>S3_MONITOR_MAX_PENDING ||
       s->pending_head>s->pending_count ||
       !snapshot_shape(&s->baseline,s->approved)) return false;
    if(!s->approved) return s->baseline.count==0 &&
       s->pending_count==0 && s->pending_head==0;
    if(!s->pending_count) return s->pending_head==0;
    if(s->pending_head>=s->pending_count ||
       !snapshot_shape(&s->candidate,true)) return false;
    uint64_t prev=0;
    for(size_t i=0;i<s->pending_count;++i) {
        const s3_account_alert_t *e=&s->pending[i];
        if(!e->token || e->token<=prev || e->token>=s->next_token ||
           (e->kind!=S3_ALERT_ADDED && e->kind!=S3_ALERT_REMOVED &&
            e->kind!=S3_ALERT_CHANGED) ||
           !nul_within(e->name,sizeof(e->name)) || e->name[0]==0 ||
           !nul_within(e->old_group,sizeof(e->old_group)) ||
           !nul_within(e->new_group,sizeof(e->new_group))) return false;
        prev=e->token;
    }
    return true;
}

bool s3_n2_checkpoint_init(s3_n2_checkpoint_t *ctx,
                           s3_account_monitor_t *live,
                           s3_account_monitor_t *scratch,
                           uint64_t trusted_recovered_sequence,
                           s3_n2_persist_fn persist, void *opaque)
{
    if (!ctx) return false;
    memset(ctx,0,sizeof(*ctx));
    if (!live || !scratch || live==scratch || !persist ||
        !monitor_shape(live) || trusted_recovered_sequence==UINT64_MAX)
        return false;
    /* No private protection against a forged recovered sequence. */
    ctx->live=live;
    ctx->scratch=scratch;
    ctx->committed_sequence=trusted_recovered_sequence;
    ctx->persist=persist;
    ctx->opaque=opaque;
    ctx->initialized=true;
    erase_scratch(ctx);
    return true;
}

static bool ready(s3_n2_checkpoint_t *ctx)
{
    return ctx && ctx->initialized && !ctx->blocked &&
           ctx->live && ctx->scratch && ctx->live!=ctx->scratch &&
           ctx->persist && ctx->live->initialized;
}

static s3_n2_result_t begin(s3_n2_checkpoint_t *ctx)
{
    if (!ready(ctx)) return S3_N2_BLOCKED;
    if(ctx->committed_sequence==UINT64_MAX) {
        ctx->blocked=true;
        return S3_N2_BLOCKED;
    }
    *ctx->scratch=*ctx->live;
    return S3_N2_COMMITTED; /* tentative scratch only */
}

static s3_n2_result_t persist_then_publish(s3_n2_checkpoint_t *ctx)
{
    const uint64_t generation=ctx->committed_sequence+1U;
    const bool durable=ctx->persist(ctx->opaque,generation,ctx->scratch);
    if (!durable) {
        /* Could be committed on disk but ACK lost. Retrying in-memory is
         * unsafe until recovering a verified last committed generation. */
        erase_scratch(ctx);
        ctx->blocked=true;
        return S3_N2_STORE_AMBIGUOUS;
    }
    *ctx->live=*ctx->scratch;
    ctx->committed_sequence=generation;
    erase_scratch(ctx);
    return S3_N2_COMMITTED;
}

s3_n2_result_t s3_n2_checkpoint_approve(
    s3_n2_checkpoint_t *ctx,const users_snapshot_t *snapshot,
    bool externally_owner_approved)
{
    if(begin(ctx)!=S3_N2_COMMITTED) return S3_N2_BLOCKED;
    if(!s3_account_monitor_approve_baseline(ctx->scratch,snapshot,
                                            externally_owner_approved)) {
        erase_scratch(ctx);
        return S3_N2_INVALID;
    }
    return persist_then_publish(ctx);
}

s3_n2_result_t s3_n2_checkpoint_observe(
    s3_n2_checkpoint_t *ctx,const users_snapshot_t *snapshot)
{
    if(begin(ctx)!=S3_N2_COMMITTED) return S3_N2_BLOCKED;
    const s3_monitor_result_t result=
        s3_account_monitor_observe(ctx->scratch,snapshot);
    if(result==S3_MONITOR_NO_CHANGE) {
        erase_scratch(ctx);
        return S3_N2_NO_CHANGE;
    }
    if(result!=S3_MONITOR_STAGED) {
        erase_scratch(ctx);
        if(result==S3_MONITOR_BUSY) return S3_N2_BUSY;
        if(result==S3_MONITOR_NOT_READY) return S3_N2_NOT_READY;
        if(result==S3_MONITOR_EXHAUSTED) ctx->blocked=true;
        return S3_N2_INVALID;
    }
    return persist_then_publish(ctx);
}

s3_n2_result_t s3_n2_checkpoint_ack(
    s3_n2_checkpoint_t *ctx,uint64_t pending_token,bool delivered)
{
    if(begin(ctx)!=S3_N2_COMMITTED) return S3_N2_BLOCKED;
    if(!delivered || !pending_token ||
       !s3_account_monitor_ack(ctx->scratch,pending_token,true)) {
        erase_scratch(ctx);
        return S3_N2_INVALID;
    }
    return persist_then_publish(ctx);
}
