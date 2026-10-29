#pragma once
#include <stddef.h>
#define DAHUA_MAX_RPC_BYTES 16384U
#define DAHUA_MAX_USERS 64U
#define DAHUA_MAX_NAME 32U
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
