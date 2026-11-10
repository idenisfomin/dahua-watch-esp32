#include "s3_account_monitor.h"

#include <limits.h>
#include <string.h>

static bool safe_name(const char *s)
{
    if (!s || !s[0]) return false;
    for (size_t i = 0; i < DAHUA_MAX_NAME; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (!c) return true;
        if (!((c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') ||
              c == '_' || c == '-' || c == '.')) return false;
    }
    return false;
}

static bool safe_group(const char *s)
{
    if (!s) return false;
    for (size_t i = 0; i < sizeof(((snapshot_user_t *)0)->group); ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (!c) return true;  /* absent optional group is represented as "" */
        if (c < 0x20 || c == 0x7f) return false;
    }
    return false;
}

static unsigned char ascii_lower(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

static bool same_name(const char *a, const char *b)
{
    for (;;) {
        const unsigned char x = (unsigned char)*a++;
        const unsigned char y = (unsigned char)*b++;
        if (ascii_lower(x) != ascii_lower(y)) return false;
        if (x == 0) return true;
    }
}

static bool valid_complete_snapshot(const users_snapshot_t *s)
{
    if (!s || s->validated_complete != 1 ||
        s->count == 0 || s->count > DAHUA_MAX_USERS) return false;
    for (size_t i = 0; i < s->count; ++i) {
        if (!safe_name(s->users[i].name) ||
            !safe_group(s->users[i].group)) return false;
        for (size_t j = 0; j < i; ++j)
            if (same_name(s->users[i].name, s->users[j].name)) return false;
    }
    return true;
}

static const snapshot_user_t *lookup(const users_snapshot_t *s, const char *name)
{
    for (size_t i = 0; i < s->count; ++i)
        if (same_name(s->users[i].name, name)) return &s->users[i];
    return NULL;
}

static bool changed(const snapshot_user_t *old, const snapshot_user_t *next)
{
    return strcmp(old->name, next->name) != 0 ||
           strcmp(old->group, next->group) != 0;
}

void s3_account_monitor_init(s3_account_monitor_t *ctx)
{
    if (!ctx) return;
    memset(ctx, 0, sizeof(*ctx));
    ctx->next_token = 1;
    ctx->initialized = true;
}

bool s3_account_monitor_approve_baseline(s3_account_monitor_t *ctx,
                                          const users_snapshot_t *snapshot,
                                          bool owner_approved)
{
    if (!ctx || !ctx->initialized || ctx->approved || ctx->blocked ||
        !owner_approved || !valid_complete_snapshot(snapshot)) return false;
    ctx->baseline = *snapshot;
    ctx->approved = true;
    return true;
}

static size_t diff_count(const users_snapshot_t *base,
                         const users_snapshot_t *next)
{
    size_t count = 0;
    for (size_t i = 0; i < base->count; ++i) {
        const snapshot_user_t *cur = lookup(next, base->users[i].name);
        if (!cur || changed(&base->users[i], cur)) ++count;
    }
    for (size_t i = 0; i < next->count; ++i)
        if (!lookup(base, next->users[i].name)) ++count;
    return count;
}

static void push(s3_account_monitor_t *ctx, s3_alert_kind_t kind,
                 const snapshot_user_t *old, const snapshot_user_t *cur)
{
    s3_account_alert_t *e = &ctx->pending[ctx->pending_count++];
    memset(e, 0, sizeof(*e));
    e->token = ctx->next_token++;
    e->kind = kind;
    /* Both source structures were validated for NUL termination. */
    if (cur) {
        memcpy(e->name, cur->name, strlen(cur->name) + 1U);
        memcpy(e->new_group, cur->group, strlen(cur->group) + 1U);
    } else if (old) {
        memcpy(e->name, old->name, strlen(old->name) + 1U);
    }
    if (old)
        memcpy(e->old_group, old->group, strlen(old->group) + 1U);
}

s3_monitor_result_t s3_account_monitor_observe(s3_account_monitor_t *ctx,
                                               const users_snapshot_t *snapshot)
{
    if (!ctx || !ctx->initialized || !ctx->approved || ctx->blocked)
        return S3_MONITOR_NOT_READY;
    if (ctx->pending_count) return S3_MONITOR_BUSY;
    if (!valid_complete_snapshot(snapshot)) return S3_MONITOR_INVALID;

    const size_t n = diff_count(&ctx->baseline, snapshot);
    if (n == 0) return S3_MONITOR_NO_CHANGE;
    if (n > S3_MONITOR_MAX_PENDING ||
        (uint64_t)n > UINT64_MAX - ctx->next_token) {
        ctx->blocked = true; /* no token reuse or silent queue truncation */
        return S3_MONITOR_EXHAUSTED;
    }

    for (size_t i = 0; i < ctx->baseline.count; ++i) {
        const snapshot_user_t *old = &ctx->baseline.users[i];
        const snapshot_user_t *cur = lookup(snapshot, old->name);
        if (!cur)
            push(ctx, S3_ALERT_REMOVED, old, NULL);
        else if (changed(old, cur))
            push(ctx, S3_ALERT_CHANGED, old, cur);
    }
    for (size_t i = 0; i < snapshot->count; ++i) {
        const snapshot_user_t *cur = &snapshot->users[i];
        if (!lookup(&ctx->baseline, cur->name))
            push(ctx, S3_ALERT_ADDED, NULL, cur);
    }

    /* n was computed before any change; not a partially committed baseline. */
    if (ctx->pending_count != n) {
        ctx->blocked = true;
        return S3_MONITOR_EXHAUSTED;
    }
    ctx->candidate = *snapshot;
    ctx->pending_head = 0;
    return S3_MONITOR_STAGED;
}

bool s3_account_monitor_peek(const s3_account_monitor_t *ctx,
                             s3_account_alert_t *alert)
{
    if (!ctx || !alert || ctx->blocked || !ctx->approved ||
        !ctx->pending_count || ctx->pending_head >= ctx->pending_count)
        return false;
    *alert = ctx->pending[ctx->pending_head];
    return true;
}

bool s3_account_monitor_ack(s3_account_monitor_t *ctx,
                            uint64_t token, bool delivered)
{
    if (!ctx || !ctx->initialized || !ctx->approved || ctx->blocked ||
        !ctx->pending_count || ctx->pending_head >= ctx->pending_count ||
        !delivered || token == 0 ||
        ctx->pending[ctx->pending_head].token != token) return false;

    ++ctx->pending_head;
    if (ctx->pending_head == ctx->pending_count) {
        /* All notifications were acknowledged by the external sender. */
        ctx->baseline = ctx->candidate;
        memset(&ctx->candidate, 0, sizeof(ctx->candidate));
        memset(ctx->pending, 0, sizeof(ctx->pending));
        ctx->pending_count = 0;
        ctx->pending_head = 0;
    }
    return true;
}
