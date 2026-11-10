#pragma once
#include <stdbool.h>
#include <stddef.h>
#define DAHUA_MAX_RPC_BYTES 16384U
#define DAHUA_MAX_USERS 64U
#define DAHUA_MAX_NAME 32U
/* Local bound, not a Dahua specification: expected list depth is 4-5.
   Checked BEFORE cJSON, whose recursive parser could exhaust a task stack. */
#define DAHUA_MAX_JSON_DEPTH 16U
typedef enum {
    SNAP_FORMAT_VALID_UNVERIFIED = 0,
    SNAP_TOO_LARGE, SNAP_MALFORMED, SNAP_REJECTED,
    SNAP_INVALID, SNAP_DUPLICATE, SNAP_TOO_MANY
} snapshot_result_t;
typedef struct {
    char name[DAHUA_MAX_NAME];
    char group[48];
} snapshot_user_t;
typedef struct {
    snapshot_user_t users[DAHUA_MAX_USERS];
    size_t count;
    /* Format validity does not prove the device returned a complete list. */
    int validated_complete;
} users_snapshot_t;
snapshot_result_t dahua_snapshot_parse(const char *json, size_t len,
                                       int expected_rpc_id, users_snapshot_t *out);
const char *snapshot_result_name(snapshot_result_t result);
/* true if [] {} nesting outside JSON strings never exceeds max_depth. */
bool dahua_json_depth_ok(const char *json, size_t len, unsigned max_depth);
