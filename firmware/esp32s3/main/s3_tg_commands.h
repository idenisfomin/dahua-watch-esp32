#ifndef S3_TG_COMMANDS_H
#define S3_TG_COMMANDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define S3_TG_CMD_MAX_JSON 8192U
#define S3_TG_CMD_MAX_BATCH 4U
#define S3_TG_CMD_MAX_REPLY 512U
#define S3_TG_CMD_MAX_USER_COUNT 64U
#define S3_TG_CMD_MAX_ALERT_COUNT 128U

typedef enum {
    S3_TG_CMD_IGNORE = 0,
    S3_TG_CMD_START,
    S3_TG_CMD_HELP,
    S3_TG_CMD_STATUS,
    S3_TG_CMD_USERS,
    S3_TG_CMD_ALERTS,
    S3_TG_CMD_MODE,
    S3_TG_CMD_PAUSE_REQUEST,
    S3_TG_CMD_UNKNOWN
} s3_tg_command_kind_t;

typedef struct {
    uint64_t update_id;
    s3_tg_command_kind_t kind;
} s3_tg_command_item_t;

typedef struct {
    s3_tg_command_item_t updates[S3_TG_CMD_MAX_BATCH];
    size_t count;
} s3_tg_command_batch_t;

/* Both values must originate in verified owner provisioning, never
 * dynamically learned from an incoming Telegram update. Positive private
 * chat IDs only; group/channel messages are rejected unconditionally. */
typedef struct {
    int64_t owner_user_id;
    int64_t owner_private_chat_id;
} s3_tg_command_owner_t;

typedef enum {
    S3_TG_MON_UNCONFIGURED = 0,
    S3_TG_MON_DEGRADED,
    S3_TG_MON_RUNNING
} s3_tg_monitor_state_t;

/* Caller-provided telemetry is NOT verified by this module. Never report
 * RUNNING from fabricated/lab data as production hardware validation. */
typedef struct {
    s3_tg_monitor_state_t monitor;
    bool users_validated_complete;
    unsigned users_count;
    bool alerts_count_verified;
    unsigned pending_alerts;
} s3_tg_command_view_t;

/*
 * Decode exactly one bounded getUpdates result. Every reply is inspected
 * before any output is committed. On error batch is completely empty.
 *
 * last_durable_update_id MUST originate from independently authenticated
 * persistent cursor and be advanced only after all effects and verified
 * reply ACKs are durably committed. The model does NOT implement storage.
 */
bool s3_tg_commands_decode(const char *json, size_t len,
                           s3_tg_command_owner_t owner,
                           uint64_t last_durable_update_id,
                           s3_tg_command_batch_t *out);

/* Fixed plain-text replies for read-only commands. Always clear output on
 * failure. For PAUSE_REQUEST returns false: a separate owner-task must
 * persist a safety suspension before declaring success. No arm/resume/delete.
 */
bool s3_tg_commands_format_reply(s3_tg_command_kind_t kind,
                                 const s3_tg_command_view_t *view,
                                 char *out, size_t capacity);

/* Checks offset range only, does not persist or transmit. */
bool s3_tg_commands_next_offset(uint64_t confirmed_id,
                                uint64_t *next_offset);

#endif
