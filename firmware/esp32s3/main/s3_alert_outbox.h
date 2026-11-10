#ifndef S3_ALERT_OUTBOX_H
#define S3_ALERT_OUTBOX_H

#include "s3_account_monitor.h"

#include <stdbool.h>
#include <stdint.h>

#define S3_OUTBOX_MAX_ATTEMPTS 8U
#define S3_OUTBOX_MAX_INFLIGHT_MS UINT64_C(15000)

/* State covers a single head event. The authoritative FIFO of up to
 * S3_MONITOR_MAX_PENDING events is held by s3_account_monitor_t.
 * This pure-C module is a RAM-only delivery scheduler; NOT durable.
 */
typedef enum {
    S3_OUTBOX_NOT_READY = 0, /* no authenticated approved baseline */
    S3_OUTBOX_IDLE,
    S3_OUTBOX_READY,
    S3_OUTBOX_WAIT,
    S3_OUTBOX_IN_FLIGHT,
    S3_OUTBOX_STALLED,
    S3_OUTBOX_EXHAUSTED,
    S3_OUTBOX_FAULT
} s3_outbox_state_t;

typedef struct {
    uint64_t id;            /* never reused within an initialized instance */
    uint64_t event_token;   /* must match the borrowed M1 head */
} s3_outbox_ticket_t;

/* Inject N2A persist-before-publish ACK. The callback MUST return true
 * only after a verified durable commit; host mocks are NOT durability. */
typedef bool (*s3_outbox_ack_callback_t)(void *opaque, uint64_t event_token);

typedef struct {
    s3_account_monitor_t *monitor; /* owned elsewhere, lifetime required */
    s3_outbox_ack_callback_t ack_callback; /* NULL: legacy RAM-only mode */
    void *ack_opaque;
    uint64_t next_ticket;
    uint64_t tracked_event;
    uint64_t active_ticket;
    uint64_t active_event;
    uint64_t claimed_at_ms;
    uint64_t retry_due_ms;
    uint64_t last_now_ms;
    uint8_t failures;
    bool initialized;
    bool clock_seen;
    bool inflight;
    bool revoked;
    bool waiting;
    bool exhausted;
    bool fault;
} s3_alert_outbox_t;

/* OWNER TASK ONLY. Resetting this struct drops retry state and is NOT an
 * authorized recovery from EXHAUSTED or FAULT. Do not do so in production. */
void s3_alert_outbox_init(s3_alert_outbox_t *ctx,
                          s3_account_monitor_t *monitor);

/* Install a persist-before-publish ACK callback only while idle.
 * Once configured, callback cannot be removed or replaced. Production
 * MUST NOT use legacy direct M1 ACK (NULL callback). */
bool s3_alert_outbox_set_ack_callback(s3_alert_outbox_t *ctx,
                                      s3_outbox_ack_callback_t callback,
                                      void *opaque);

/* Poll revokes an overdue operation but CANNOT retire its socket/TLS.
 * A revoked operation must still complete with io_retired=true before retry.
 * A backward monotonic clock triggers terminal FAULT. */
s3_outbox_state_t s3_alert_outbox_poll(s3_alert_outbox_t *ctx,
                                      uint64_t now_ms);

/* Claim only the M1 head, when eligible; gives a unique attempt ticket. */
bool s3_alert_outbox_claim(s3_alert_outbox_t *ctx, uint64_t now_ms,
                           s3_outbox_ticket_t *ticket,
                           s3_account_alert_t *event);

/* Signal loss/revocation. Does not release or free any network resource. */
bool s3_alert_outbox_revoke(s3_alert_outbox_t *ctx,
                            s3_outbox_ticket_t ticket);

/* Accept only matching active ticket AND external io_retired proof.
 * delivered=true must be a strict verified Telegram Bot API response.
 * Returns true for accepted finalization, including failed delivery.
 * Only accepted on-time unrevo(k)ed successful delivery may ACK M1.
 * "io_retired" is a future network adapter obligation: a model Boolean
 * supplied by host tests is NOT proof that real TCP/TLS has retired. */
bool s3_alert_outbox_complete(s3_alert_outbox_t *ctx,
                               s3_outbox_ticket_t ticket,
                               bool delivered, bool io_retired,
                               uint64_t now_ms);

#endif
