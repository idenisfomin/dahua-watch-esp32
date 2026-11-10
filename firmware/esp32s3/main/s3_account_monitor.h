#ifndef S3_ACCOUNT_MONITOR_H
#define S3_ACCOUNT_MONITOR_H

#include "dahua_snapshot.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define S3_MONITOR_MAX_PENDING (DAHUA_MAX_USERS * 2U)

typedef enum {
    S3_ALERT_ADDED = 1,
    S3_ALERT_REMOVED,
    S3_ALERT_CHANGED
} s3_alert_kind_t;

typedef struct {
    uint64_t token;                  /* owner-local; NOT durable across reboot */
    s3_alert_kind_t kind;
    char name[DAHUA_MAX_NAME];       /* account, never a secret credential */
    char old_group[48];
    char new_group[48];
} s3_account_alert_t;

typedef enum {
    S3_MONITOR_NO_CHANGE = 0,
    S3_MONITOR_STAGED,
    S3_MONITOR_NOT_READY,
    S3_MONITOR_INVALID,
    S3_MONITOR_BUSY,
    S3_MONITOR_EXHAUSTED
} s3_monitor_result_t;

/*
 * Single-owner C11 state machine, no heap and no SDK calls.
 * This structure is large: allocate statically, NEVER on the FreeRTOS stack.
 * This is NOT an allowlist, trusted provisioning, or a durable alert store.
 * Existing parser returns validated_complete=0; caller must supply a
 * separately proven full snapshot and an AUTHENTICATED owner approval.
 */
typedef struct {
    users_snapshot_t baseline;
    users_snapshot_t candidate;
    s3_account_alert_t pending[S3_MONITOR_MAX_PENDING];
    size_t pending_count;
    size_t pending_head;
    uint64_t next_token;
    bool initialized;
    bool approved;
    bool blocked;
} s3_account_monitor_t;

void s3_account_monitor_init(s3_account_monitor_t *ctx);

/* approval=true alone is NOT authentication; caller must establish it. */
bool s3_account_monitor_approve_baseline(s3_account_monitor_t *ctx,
                                          const users_snapshot_t *snapshot,
                                          bool owner_approved);

/* A pending transaction is never overwritten by later observations. */
s3_monitor_result_t s3_account_monitor_observe(s3_account_monitor_t *ctx,
                                               const users_snapshot_t *snapshot);

/* Returns a COPY; repeated reads return the same event until true ACK. */
bool s3_account_monitor_peek(const s3_account_monitor_t *ctx,
                             s3_account_alert_t *alert);

/* 'delivered' requires verified Telegram HTTP 200 + JSON ok=true externally.
 * False or mismatched token cannot consume an event or advance baseline. */
bool s3_account_monitor_ack(s3_account_monitor_t *ctx, uint64_t token,
                            bool delivered);

#endif
