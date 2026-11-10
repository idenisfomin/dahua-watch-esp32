#include "s3_autodelete_model.h"

#include <string.h>

/* No OS, ESP-IDF, Dahua, HTTP, storage, callbacks, or other side effects. */

static unsigned char lower_ascii(unsigned char c)
{
    return (c>='A' && c<='Z') ? (unsigned char)(c+('a'-'A')) : c;
}

static bool same_name(const char *a, const char *b)
{
    for (;;) {
        const unsigned char x=lower_ascii((unsigned char)*a++);
        const unsigned char y=lower_ascii((unsigned char)*b++);
        if (x!=y) return false;
        if (x==0U) return true;
    }
}

static bool valid_name(const char name[DAHUA_MAX_NAME])
{
    if (!name || name[0]=='\0') return false;
    for (size_t i=0;i<DAHUA_MAX_NAME;++i) {
        const unsigned char c=(unsigned char)name[i];
        if (!c) return true;
        if (!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
              (c>='0' && c<='9') || c=='_' || c=='-' || c=='.'))
            return false;
    }
    return false;
}

static bool valid_group(const char group[48])
{
    if (!group) return false;
    for (size_t i=0;i<48U;++i) {
        const unsigned char c=(unsigned char)group[i];
        if (c==0U) return true;
        if (c<0x20U || c>0x7eU) return false;
    }
    return false;
}

static const snapshot_user_t *find_user(const users_snapshot_t *s,
                                        const char *name)
{
    for (size_t i=0;i<s->count;++i) {
        if (same_name(s->users[i].name,name)) return &s->users[i];
    }
    return NULL;
}

static bool valid_complete(const users_snapshot_t *s)
{
    if (!s || s->validated_complete!=1 ||
        s->count==0U || s->count>DAHUA_MAX_USERS) return false;
    for (size_t i=0;i<s->count;++i) {
        if (!valid_name(s->users[i].name) ||
            !valid_group(s->users[i].group)) return false;
        for (size_t j=0;j<i;++j)
            if (same_name(s->users[j].name,s->users[i].name)) return false;
    }
    const snapshot_user_t *admin=find_user(s,"admin");
    return admin && same_name(admin->group,"admin");
}

static bool all_approved_unchanged(const users_snapshot_t *approved,
                                   const users_snapshot_t *current)
{
    /* If even an allowed account is missing/modified, the observed list may
     * be partial or compromised. Never plan a destructive operation. */
    for (size_t i=0;i<approved->count;++i) {
        const snapshot_user_t *u=find_user(current,approved->users[i].name);
        if (!u || strcmp(u->group,approved->users[i].group)!=0) return false;
    }
    return true;
}

static bool reserved_account(const char *name)
{
    static const char *const reserved[]={
        "admin","root","system","default","888888","666666"
    };
    for (size_t i=0;i<sizeof(reserved)/sizeof(reserved[0]);++i)
        if (same_name(name,reserved[i])) return true;
    return false;
}

/* Order independent: authenticated freshness/identity NOT proven by this. */
static bool same_snapshot(const users_snapshot_t *a,const users_snapshot_t *b)
{
    if (a->count!=b->count) return false;
    for (size_t i=0;i<a->count;++i) {
        const snapshot_user_t *next=find_user(b,a->users[i].name);
        if (!next || strcmp(a->users[i].group,next->group)!=0) return false;
    }
    return true;
}

static bool same_approved_accounts(const users_snapshot_t *approved,
                                    const users_snapshot_t *before,
                                    const users_snapshot_t *after)
{
    /* Account/group changes among previously authorized identities
     * invalidate interpretation of a completed simulated operation. */
    for (size_t i=0;i<approved->count;++i) {
        const snapshot_user_t *a=find_user(before,approved->users[i].name);
        const snapshot_user_t *b=find_user(after,approved->users[i].name);
        if ((a==NULL)!=(b==NULL)) return false;
        if (a && strcmp(a->group,b->group)!=0) return false;
    }
    return true;
}

static s3_ad_result_t suspend(s3_ad_model_t *ctx)
{
    ctx->state=S3_AD_SUSPENDED;
    ctx->active_token=0U;
    return S3_AD_RESULT_SUSPENDED;
}

void s3_ad_model_init(s3_ad_model_t *ctx)
{
    if (!ctx) return;
    memset(ctx,0,sizeof(*ctx));
    ctx->initialized=true;
    ctx->state=S3_AD_DISARMED;
    ctx->next_token=1U;
}

bool s3_ad_model_configure(s3_ad_model_t *ctx,
                           const users_snapshot_t *approved,
                           bool owner_approved,
                           uint8_t max_intents)
{
    if (!ctx || !ctx->initialized || ctx->state!=S3_AD_DISARMED ||
        !owner_approved || !valid_complete(approved) ||
        max_intents==0U || max_intents>S3_AD_MAX_SIMULATED_INTENTS)
        return false;

    ctx->approved_names=*approved;
    ctx->max_intents=max_intents;
    ctx->state=S3_AD_OBSERVING;
    return true;
}

s3_ad_result_t s3_ad_model_observe(s3_ad_model_t *ctx,
                                   const users_snapshot_t *snapshot,
                                   uint64_t observation_sequence)
{
    if (!ctx || !ctx->initialized ||
        ctx->state==S3_AD_DISARMED) return S3_AD_RESULT_DISARMED;
    if (ctx->state==S3_AD_SUSPENDED) return S3_AD_RESULT_SUSPENDED;

    if (observation_sequence==0U ||
        observation_sequence<=ctx->last_sequence ||
        !valid_complete(snapshot) ||
        !all_approved_unchanged(&ctx->approved_names,snapshot))
        return suspend(ctx);

    ctx->last_sequence=observation_sequence;

    const snapshot_user_t *unknown=NULL;
    size_t unknown_count=0U;
    for (size_t i=0;i<snapshot->count;++i) {
        const snapshot_user_t *u=&snapshot->users[i];
        if (find_user(&ctx->approved_names,u->name)) continue;
        if (++unknown_count>1U ||
            reserved_account(u->name) ||
            !same_name(u->group,"user"))
            return suspend(ctx);
        unknown=u;
    }

    if (ctx->state==S3_AD_AWAITING_REOBSERVATION) {
        /* Removal cannot be attributed to this model merely from absence.
         * Any intervening changes to approved identities are ambiguous. */
        if (unknown_count!=0U ||
            find_user(snapshot,ctx->pending_name)!=NULL ||
            !same_approved_accounts(&ctx->approved_names,&ctx->staged,snapshot))
            return suspend(ctx);
        memset(&ctx->staged,0,sizeof(ctx->staged));
        memset(ctx->pending_name,0,sizeof(ctx->pending_name));
        ctx->active_token=0U;
        ctx->state=S3_AD_OBSERVING;
        return S3_AD_RESULT_ABSENT_NOT_ATTRIBUTED;
    }

    if (unknown_count==0U) {
        memset(&ctx->staged,0,sizeof(ctx->staged));
        memset(ctx->pending_name,0,sizeof(ctx->pending_name));
        ctx->state=S3_AD_OBSERVING;
        return S3_AD_RESULT_NONE;
    }

    if (ctx->simulated_intents>=ctx->max_intents)
        return suspend(ctx);

    if (ctx->state==S3_AD_READY_SIMULATION)
        return suspend(ctx); /* an unclaimed READY cannot be left stale */

    if (ctx->state==S3_AD_STAGED) {
        if (!same_name(ctx->pending_name,unknown->name) ||
            !same_snapshot(&ctx->staged,snapshot))
            return suspend(ctx);
        ctx->state=S3_AD_READY_SIMULATION;
        return S3_AD_RESULT_SIMULATION_READY;
    }

    if (ctx->state!=S3_AD_OBSERVING)
        return suspend(ctx);

    /* Already validated, terminated, and bounded by the snapshot parser. */
    const size_t len=strlen(unknown->name);
    memcpy(ctx->pending_name,unknown->name,len+1U);
    ctx->staged=*snapshot;
    ctx->state=S3_AD_STAGED;
    return S3_AD_RESULT_STAGED;
}

bool s3_ad_model_claim_simulated_intent(
    s3_ad_model_t *ctx, char name[DAHUA_MAX_NAME], uint64_t *token)
{
    if (name) memset(name,0,DAHUA_MAX_NAME);
    if (token) *token=0U;
    if (!ctx || !ctx->initialized || !name || !token ||
        ctx->state!=S3_AD_READY_SIMULATION ||
        ctx->simulated_intents>=ctx->max_intents ||
        ctx->next_token==0U || ctx->next_token==UINT64_MAX) return false;

    const size_t len=strlen(ctx->pending_name);
    if (len==0U || len>=DAHUA_MAX_NAME) {
        (void)suspend(ctx);
        return false;
    }
    memcpy(name,ctx->pending_name,len+1U);
    ctx->active_token=ctx->next_token++;
    *token=ctx->active_token;
    ++ctx->simulated_intents;
    ctx->state=S3_AD_AWAITING_REOBSERVATION;
    return true;
}

void s3_ad_model_fault(s3_ad_model_t *ctx)
{
    if (!ctx || !ctx->initialized || ctx->state==S3_AD_DISARMED) return;
    (void)suspend(ctx);
}

bool s3_ad_model_production_admitted(void)
{
    return false;
}
