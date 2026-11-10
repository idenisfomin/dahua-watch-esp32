#include "s3_provisioning_policy.h"

#include <limits.h>
#include <string.h>

static bool any_nonzero(const uint8_t *data, size_t count)
{
    if (!data) return false;
    unsigned char seen=0;
    for (size_t i=0;i<count;++i) seen |= data[i];
    return seen!=0;
}

static bool policy_clock(s3_prov_policy_t *ctx,uint64_t now)
{
    if(ctx->clock_seen && now<ctx->last_now_ms) {
        ctx->state=S3_PROV_FAULT;
        return false;
    }
    ctx->last_now_ms=now;
    ctx->clock_seen=true;
    return true;
}

static bool within_window(s3_prov_policy_t *ctx,uint64_t now)
{
    if (!policy_clock(ctx,now)) return false;
    if(now>=ctx->deadline_ms) {
        ctx->state=S3_PROV_DEGRADED;
        return false;
    }
    return true;
}

static bool safe_reference(const char *ref,size_t capacity)
{
    if (!ref || !capacity || !ref[0] || ref[0]=='.' || ref[0]=='-')
        return false;
    unsigned char previous=0;
    for(size_t i=0;i<capacity;++i) {
        const unsigned char c=(unsigned char)ref[i];
        if (!c) return previous!='.' && previous!='-';
        if(c=='.' && previous=='.') return false;
        if(!((c>='a' && c<='z') ||
             (c>='A' && c<='Z') ||
             (c>='0' && c<='9') ||
             c=='_' || c=='-' || c=='.')) return false;
        previous=c;
    }
    return false;
}

static bool safe_hostname(const char *host,size_t capacity)
{
    if(!host || !host[0]) return false;
    unsigned char previous=0;
    bool in_label=false;
    for(size_t i=0;i<capacity;++i) {
        const unsigned char c=(unsigned char)host[i];
        if (!c) return in_label && previous!='-' && previous!='.';
        if (c=='.') {
            if(!in_label || previous=='-') return false;
            in_label=false;
        } else if(c=='-') {
            if(!in_label) return false;
            in_label=true;
        } else if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
                 (c>='0'&&c<='9')) {
            in_label=true;
        } else return false; /* includes @ / : \r \n and userinfo */
        previous=c;
    }
    return false;
}

bool s3_prov_config_valid(const s3_prov_config_t *c,
                          uint64_t current_generation)
{
    if (!c || c->schema_version!=S3_PROV_SCHEMA_VERSION ||
        current_generation==UINT64_MAX ||
        c->generation!=current_generation+1U ||
        !safe_reference(c->wifi_secret_ref,sizeof(c->wifi_secret_ref)) ||
        !safe_reference(c->dahua_secret_ref,sizeof(c->dahua_secret_ref)) ||
        !safe_reference(c->telegram_secret_ref,sizeof(c->telegram_secret_ref)) ||
        !safe_hostname(c->dahua_host,sizeof(c->dahua_host)) ||
        !c->dahua_port ||
        c->ca_policy!=S3_PROV_CA_POLICY_REQUIRED ||
        !c->dahua_require_tls ||
        !c->telegram_numeric_chat ||
        c->telegram_numeric_chat< -INT64_C(4503599627370496) ||
        c->telegram_numeric_chat> INT64_C(4503599627370496))
        return false;
    return true;
}

bool s3_prov_policy_init(s3_prov_policy_t *ctx,
                         const uint8_t device_id[S3_PROV_DEVICE_ID_BYTES])
{
    if (!ctx) return false;
    memset(ctx,0,sizeof(*ctx));
    if(!any_nonzero(device_id,S3_PROV_DEVICE_ID_BYTES)) return false;
    memcpy(ctx->device_id,device_id,S3_PROV_DEVICE_ID_BYTES);
    ctx->state=S3_PROV_UNPROVISIONED;
    ctx->initialized=true;
    return true;
}

bool s3_prov_open_maintenance(s3_prov_policy_t *ctx, bool physical_gate_hint,
                              uint64_t now_ms, uint64_t window_ms)
{
    if (!ctx || !ctx->initialized || ctx->state==S3_PROV_FAULT ||
        (ctx->state!=S3_PROV_UNPROVISIONED &&
         ctx->state!=S3_PROV_ACTIVE) ||
        !physical_gate_hint || !window_ms ||
        window_ms>S3_PROV_WINDOW_MAX_MS)
        return false;
    if(!policy_clock(ctx,now_ms)) return false;
    if(window_ms>UINT64_MAX-now_ms) {
        ctx->state=S3_PROV_FAULT;
        return false;
    }
    ctx->deadline_ms=now_ms+window_ms;
    ctx->state=S3_PROV_MAINTENANCE;
    ctx->auth_failures=0;
    memset(ctx->nonce,0,sizeof(ctx->nonce));
    memset(&ctx->staged,0,sizeof(ctx->staged));
    return true;
}

bool s3_prov_begin_pairing(s3_prov_policy_t *ctx,uint64_t epoch,
                           const uint8_t nonce[S3_PROV_NONCE_BYTES],
                           uint64_t now_ms)
{
    if(!ctx || !ctx->initialized ||
       ctx->state!=S3_PROV_MAINTENANCE) return false;
    if(!within_window(ctx,now_ms)) return false;
    if(!any_nonzero(nonce,S3_PROV_NONCE_BYTES) ||
       epoch<=ctx->previous_epoch || epoch==UINT64_MAX) {
        ctx->state=S3_PROV_FAULT;
        return false;
    }
    memcpy(ctx->nonce,nonce,S3_PROV_NONCE_BYTES);
    ctx->epoch=epoch;
    ctx->previous_epoch=epoch;
    ctx->state=S3_PROV_PAIRING;
    return true;
}

bool s3_prov_authorize(s3_prov_policy_t *ctx, s3_prov_verify_fn verify,
                       void *opaque, const uint8_t *proof,
                       size_t proof_size,uint64_t now_ms)
{
    if(!ctx || !ctx->initialized ||
       ctx->state!=S3_PROV_PAIRING) return false;
    if(!within_window(ctx,now_ms)) return false;
    const bool accepted=verify && proof && proof_size>0 &&
        proof_size<=512U &&
        verify(opaque,ctx->device_id,ctx->nonce,ctx->epoch,
               proof,proof_size);
    if(!accepted) {
        if(++ctx->auth_failures>=S3_PROV_AUTH_FAIL_LIMIT)
            ctx->state=S3_PROV_FAULT;
        return false;
    }
    ctx->state=S3_PROV_AUTHORIZED;
    return true;
}

bool s3_prov_stage(s3_prov_policy_t *ctx,const s3_prov_config_t *config,
                   uint64_t now_ms)
{
    if(!ctx || !ctx->initialized ||
       ctx->state!=S3_PROV_AUTHORIZED) return false;
    if(!within_window(ctx,now_ms)) return false;
    if(!s3_prov_config_valid(config,ctx->committed_generation))
        return false;
    ctx->staged=*config;
    ctx->state=S3_PROV_VALIDATED;
    return true;
}

bool s3_prov_commit(s3_prov_policy_t *ctx,
                    s3_prov_secure_store_fn secure_write,
                    s3_prov_secure_store_fn secure_readback,
                    void *opaque,uint64_t now_ms)
{
    if(!ctx || !ctx->initialized ||
       ctx->state!=S3_PROV_VALIDATED) return false;
    if(!within_window(ctx,now_ms)) return false;
    if(!secure_write || !secure_readback) {
        ctx->state=S3_PROV_DEGRADED;
        return false;
    }
    ctx->state=S3_PROV_COMMITTING;
    const bool written=secure_write(opaque,&ctx->staged);
    const bool confirmed=written && secure_readback(opaque,&ctx->staged);
    if(!confirmed) {
        memset(&ctx->staged,0,sizeof(ctx->staged));
        ctx->state=S3_PROV_DEGRADED;
        return false;
    }
    ctx->committed_generation=ctx->staged.generation;
    memset(&ctx->staged,0,sizeof(ctx->staged));
    memset(ctx->nonce,0,sizeof(ctx->nonce));
    ctx->state=S3_PROV_ACTIVE;
    return true;
}

bool s3_prov_model_committed(const s3_prov_policy_t *ctx)
{
    return ctx && ctx->initialized && ctx->state==S3_PROV_ACTIVE &&
        ctx->committed_generation>0;
}
