#ifndef S3_N2_CHECKPOINT_H
#define S3_N2_CHECKPOINT_H

#include "s3_account_monitor.h"
#include <stdbool.h>
#include <stdint.h>

/* OFFLINE coordinator only. This is NOT NVS or an on-device durable outbox.
 * A real callback must write an authenticated, encrypted, versioned checkpoint
 * atomically and report durable success. Host mocks do NOT prove this.
 *
 * Allocate live, scratch and coordinator statically. The M1 structure is
 * large; never put two copies on a FreeRTOS stack.
 * Single owner task. The existing M2B scheduler is not yet wired through
 * this coordinator and must not be activated as a durable production path.
 */
typedef bool (*s3_n2_persist_fn)(void *opaque, uint64_t generation,
                                const s3_account_monitor_t *proposed);

typedef enum {
    S3_N2_COMMITTED = 0,
    S3_N2_NO_CHANGE,
    S3_N2_INVALID,
    S3_N2_BUSY,
    S3_N2_NOT_READY,
    S3_N2_STORE_AMBIGUOUS,
    S3_N2_BLOCKED
} s3_n2_result_t;

typedef struct {
    s3_account_monitor_t *live;
    s3_account_monitor_t *scratch;
    uint64_t committed_sequence; /* restored only from verified durable store */
    s3_n2_persist_fn persist;
    void *opaque;
    bool initialized;
    bool blocked;       /* sticky after ambiguous commit or overflow */
} s3_n2_checkpoint_t;

/* trusted_recovered_sequence: model input, NOT hardware authentication. */
bool s3_n2_checkpoint_init(s3_n2_checkpoint_t *ctx,
                           s3_account_monitor_t *live,
                           s3_account_monitor_t *scratch,
                           uint64_t trusted_recovered_sequence,
                           s3_n2_persist_fn persist, void *opaque);

s3_n2_result_t s3_n2_checkpoint_approve(
    s3_n2_checkpoint_t *ctx, const users_snapshot_t *snapshot,
    bool externally_owner_approved);
s3_n2_result_t s3_n2_checkpoint_observe(
    s3_n2_checkpoint_t *ctx, const users_snapshot_t *snapshot);
/* delivered must be a verified Bot API result AND the network owner must
 * separately prove io_retired. This module does not prove either condition. */
s3_n2_result_t s3_n2_checkpoint_ack(
    s3_n2_checkpoint_t *ctx, uint64_t pending_token, bool delivered);
#endif
