#include "s3_alert_outbox.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

static bool clock_ok(s3_alert_outbox_t *ctx, uint64_t now)
{
    if (ctx->clock_seen && now < ctx->last_now_ms) {
        ctx->fault=true;
        return false;
    }
    ctx->last_now_ms=now;
    ctx->clock_seen=true;
    return true;
}

static uint64_t backoff_ms(uint8_t failures)
{
    /* The eighth failed operation is exhausted, so no 8th retry. */
    static const uint64_t delays[] = {
        UINT64_C(1000), UINT64_C(2000), UINT64_C(4000),
        UINT64_C(8000), UINT64_C(16000), UINT64_C(32000),
        UINT64_C(60000)
    };
    if (!failures) return 0U;
    const size_t i=(size_t)failures-1U;
    return delays[i < sizeof(delays)/sizeof(delays[0])
                  ? i : sizeof(delays)/sizeof(delays[0])-1U];
}

static bool head(s3_alert_outbox_t *ctx, s3_account_alert_t *event)
{
    return ctx->monitor &&
           s3_account_monitor_peek(ctx->monitor,event);
}

void s3_alert_outbox_init(s3_alert_outbox_t *ctx,
                          s3_account_monitor_t *monitor)
{
    if (!ctx) return;
    memset(ctx,0,sizeof(*ctx));
    ctx->monitor=monitor;
    ctx->next_ticket=1U;
    ctx->initialized=true;
}

bool s3_alert_outbox_set_ack_callback(s3_alert_outbox_t *ctx,
                                      s3_outbox_ack_callback_t callback,
                                      void *opaque)
{
    if (!ctx || !ctx->initialized || !ctx->monitor || !callback ||
        ctx->ack_callback || ctx->inflight || ctx->tracked_event ||
        ctx->failures || ctx->waiting || ctx->exhausted || ctx->fault)
        return false;
    ctx->ack_callback = callback;
    ctx->ack_opaque = opaque;
    return true;
}

s3_outbox_state_t s3_alert_outbox_poll(s3_alert_outbox_t *ctx,
                                      uint64_t now_ms)
{
    if (!ctx || !ctx->initialized) return S3_OUTBOX_FAULT;
    if (ctx->fault || !clock_ok(ctx,now_ms)) return S3_OUTBOX_FAULT;
    if (!ctx->monitor || !ctx->monitor->initialized ||
        !ctx->monitor->approved) return S3_OUTBOX_NOT_READY;
    if (ctx->monitor->blocked ||
        ctx->monitor->pending_head>ctx->monitor->pending_count) {
        ctx->fault=true;
        return S3_OUTBOX_FAULT;
    }
    if (ctx->exhausted) return S3_OUTBOX_EXHAUSTED;

    s3_account_alert_t current={0};
    const bool found=head(ctx,&current);
    if ((ctx->monitor->pending_count>ctx->monitor->pending_head && !found) ||
        (ctx->tracked_event && (!found ||
        current.token!=ctx->tracked_event))) {
        ctx->fault=true;
        return S3_OUTBOX_FAULT;
    }
    if (ctx->inflight) {
        if (now_ms-ctx->claimed_at_ms>=S3_OUTBOX_MAX_INFLIGHT_MS)
            ctx->revoked=true;
        return ctx->revoked ? S3_OUTBOX_STALLED : S3_OUTBOX_IN_FLIGHT;
    }
    if (!found) {
        if (ctx->waiting || ctx->failures) {
            ctx->fault=true;
            return S3_OUTBOX_FAULT;
        }
        return S3_OUTBOX_IDLE;
    }
    if (ctx->waiting && now_ms<ctx->retry_due_ms)
        return S3_OUTBOX_WAIT;
    return S3_OUTBOX_READY;
}

bool s3_alert_outbox_claim(s3_alert_outbox_t *ctx, uint64_t now_ms,
                           s3_outbox_ticket_t *ticket,
                           s3_account_alert_t *event)
{
    if (!ctx || !ticket || !event) return false;
    if (s3_alert_outbox_poll(ctx,now_ms)!=S3_OUTBOX_READY)
        return false;

    s3_account_alert_t current={0};
    if (!head(ctx,&current) || !current.token || current.token==UINT64_MAX ||
        ctx->next_ticket==UINT64_MAX ||
        UINT64_MAX-now_ms<S3_OUTBOX_MAX_INFLIGHT_MS) {
        ctx->fault=true;
        return false;
    }
    if (!ctx->tracked_event) ctx->tracked_event=current.token;
    ctx->active_ticket=ctx->next_ticket++;
    ctx->active_event=current.token;
    ctx->claimed_at_ms=now_ms;
    ctx->inflight=true;
    ctx->revoked=false;
    ctx->waiting=false;
    ticket->id=ctx->active_ticket;
    ticket->event_token=ctx->active_event;
    *event=current;
    return true;
}

bool s3_alert_outbox_revoke(s3_alert_outbox_t *ctx,
                            s3_outbox_ticket_t ticket)
{
    if (!ctx || !ctx->initialized || ctx->fault ||
        !ctx->inflight || ticket.id==0 ||
        ticket.id!=ctx->active_ticket ||
        ticket.event_token!=ctx->active_event) return false;
    ctx->revoked=true;
    return true;
}

bool s3_alert_outbox_complete(s3_alert_outbox_t *ctx,
                               s3_outbox_ticket_t ticket,
                               bool delivered, bool io_retired,
                               uint64_t now_ms)
{
    if (!ctx || !ctx->initialized || ctx->fault ||
        !ctx->inflight || ticket.id==0 ||
        ticket.id!=ctx->active_ticket ||
        ticket.event_token!=ctx->active_event) return false;
    /* No ACK even for a delivered=true callback until the actual
     * transport owner has proved complete resource retirement. */
    if (!io_retired) return false;
    const s3_outbox_state_t state=s3_alert_outbox_poll(ctx,now_ms);
    if (state==S3_OUTBOX_FAULT) return false;
    s3_account_alert_t current={0};
    if (!head(ctx,&current) ||
        current.token!=ctx->active_event) {
        ctx->fault=true;
        return false;
    }

    const bool may_ack=delivered && !ctx->revoked &&
                       state==S3_OUTBOX_IN_FLIGHT;
    if (may_ack) {
        const bool callback_ok = ctx->ack_callback
            ? ctx->ack_callback(ctx->ack_opaque, current.token)
            : s3_account_monitor_ack(ctx->monitor, current.token, true);
        /* A callback returning true is not evidence that M1 consumed the
         * claimed head. Reject success without an observable head advance.
         * This check is structural; it does not prove persistence. */
        s3_account_alert_t after = {0};
        const bool pending = ctx->monitor->pending_count >
                             ctx->monitor->pending_head;
        if (!callback_ok || !ctx->monitor->initialized ||
            !ctx->monitor->approved || ctx->monitor->blocked ||
            ctx->monitor->pending_count > S3_MONITOR_MAX_PENDING ||
            ctx->monitor->pending_head > ctx->monitor->pending_count ||
            (!pending && ctx->monitor->pending_count != 0) ||
            (pending &&
             (!s3_account_monitor_peek(ctx->monitor, &after) ||
              after.token == current.token))) {
            ctx->fault = true;
            return false;
        }
    }

    ctx->inflight=false;
    ctx->active_ticket=0U;
    ctx->active_event=0U;
    ctx->claimed_at_ms=0U;
    ctx->revoked=false;
    if (may_ack) {
        ctx->tracked_event=0U;
        ctx->failures=0U;
        ctx->waiting=false;
        ctx->retry_due_ms=0U;
        return true;
    }

    if (ctx->failures>=S3_OUTBOX_MAX_ATTEMPTS) {
        ctx->fault=true;
        return false;
    }
    ++ctx->failures;
    if (ctx->failures==S3_OUTBOX_MAX_ATTEMPTS) {
        ctx->exhausted=true;
        return true;
    }
    const uint64_t delay=backoff_ms(ctx->failures);
    if (UINT64_MAX-now_ms<delay) {
        ctx->fault=true;
        return false;
    }
    ctx->retry_due_ms=now_ms+delay;
    ctx->waiting=true;
    return true;
}
