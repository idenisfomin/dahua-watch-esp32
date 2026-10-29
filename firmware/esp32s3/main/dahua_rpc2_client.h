#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "dahua_snapshot.h"

/*
 * Transport is injected for negative/fault tests. It must:
 * - POST only to selected RPC2 endpoint, with bounded timeout
 * - reject status !=200, redirects, incomplete/oversized body
 * - return exact response length (may contain no terminating NUL)
 * - never log request/response, credentials or session.
 * No network calls occur until a transport is explicitly supplied and run.
 */
typedef bool (*dahua_rpc2_send_fn)(void *context, bool login_endpoint,
    const char *request, size_t request_len,
    char *response, size_t response_capacity, size_t *response_len);

typedef enum {
    DAHUA_RPC2_UNVERIFIED = 0, /* format valid; completeness NOT established */
    DAHUA_RPC2_INVALID_ARGUMENT,
    DAHUA_RPC2_TRANSPORT_ERROR,
    DAHUA_RPC2_CHALLENGE_INVALID,
    DAHUA_RPC2_AUTH_REJECTED,
    DAHUA_RPC2_LIST_INVALID,
    DAHUA_RPC2_LOGOUT_FAILED,
    DAHUA_RPC2_MEMORY_ERROR
} dahua_rpc2_result_t;

const char *dahua_rpc2_result_name(dahua_rpc2_result_t result);

/*
 * Perform exactly one read-only session (no internal retries).
 * Tries logout if a challenge session exists, even after later failure.
 * On failure output is zeroed. On UNVERIFIED, parsed accounts are
 * for diagnostics only: validated_complete is always 0.
 * Caller must never update a baseline or delete users from this output.
 */
dahua_rpc2_result_t dahua_rpc2_read_users_once(
    dahua_rpc2_send_fn send, void *context, const char *username,
    const char *password, users_snapshot_t *output);
