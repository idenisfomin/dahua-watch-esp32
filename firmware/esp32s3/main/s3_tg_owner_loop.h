#ifndef S3_TG_OWNER_LOOP_H
#define S3_TG_OWNER_LOOP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "s3_tg_command_worker.h"
#include "s3_tg_updates_https.h"

#define S3_TG_OWNER_MAX_CURSOR UINT64_C(9007199254740990)
#define S3_TG_OWNER_BUFFER_BYTES S3_TG_CMD_MAX_JSON

typedef enum {
    S3_TG_OWNER_UNCONFIGURED = 0,
    S3_TG_OWNER_IDLE,
    S3_TG_OWNER_WAIT,
    S3_TG_OWNER_PROCESSED,
    S3_TG_OWNER_FAULT
} s3_tg_owner_result_t;

/* Caller-provided callbacks; host mocks do NOT prove persistent security.
 * Network function must return an admitted and stable owner epoch;
 * changes invalidate results from all older transport operations.
 *
 * fetch/post MUST own and retire all network resources synchronously,
 * including on failures, before returning. This is an unproven SDK/HIL
 * requirement; no task should be activated until cancellation is verified.
 */
typedef bool (*s3_tg_owner_net_fn)(void *context, uint64_t *epoch);
typedef bool (*s3_tg_owner_fetch_fn)(void *context,const char *token,
                                    uint64_t confirmed_update_id,
                                    char *response,size_t capacity,size_t *len);
typedef bool (*s3_tg_owner_cursor_read_fn)(void *context,uint64_t *last);
typedef bool (*s3_tg_owner_view_fn)(void *context,s3_tg_command_view_t *out);

typedef struct {
    s3_tg_owner_net_fn network;
    s3_tg_owner_fetch_fn fetch;
    s3_tg_post_fn post;
    s3_tg_owner_cursor_read_fn read_cursor;
    s3_tg_cmd_commit_fn commit_cursor;
    s3_tg_owner_view_fn read_view;
    s3_tg_cmd_durable_pause_fn durable_pause; /* NULL: /pause blocked */
    void *context; /* external ownership + lifetime */
    s3_tg_command_owner_t owner;
    const char *token;    /* borrowed, volatile, not stored in this module */
    const char *chat_id;  /* borrowed; must match owner.private_chat_id */
} s3_tg_owner_config_t;

/* Large workspace MUST be static/heap-allocated only after memory profiling.
 * No hidden heap allocations in the module (cJSON needs bounded heap). */
typedef struct {
    char inbound[S3_TG_OWNER_BUFFER_BYTES];
    s3_tg_buffers_t outbound;
    s3_tg_command_batch_t batch;
} s3_tg_owner_workspace_t;

typedef struct {
    s3_tg_owner_config_t config;
    s3_tg_owner_workspace_t *workspace;
    uint64_t next_due_ms;
    uint64_t last_now_ms;
    uint8_t consecutive_failures;
    bool initialized;
    bool clock_seen;
    bool blocked;
} s3_tg_owner_loop_t;

/* Init NEVER starts Wi-Fi or Telegram, loads credentials or initializes NVS.
 * Host mocks are fixtures; no network admission is granted by init.
 */
bool s3_tg_owner_loop_init(s3_tg_owner_loop_t *ctx,
                           const s3_tg_owner_config_t *config,
                           s3_tg_owner_workspace_t *workspace);

/* One bounded synchronous poll attempt or an explicit WAIT/FAULT.
 * Caller controls task pacing, Wi-Fi epoch and verified clock readiness.
 */
s3_tg_owner_result_t s3_tg_owner_loop_tick(s3_tg_owner_loop_t *ctx,
                                            uint64_t monotonic_now_ms);

/* Stops work in this instance, not an ESP-IDF or Telegram transport.
 * The caller must separately retire sockets and wipe the borrowed token.
 */
void s3_tg_owner_loop_fault(s3_tg_owner_loop_t *ctx);

#endif
