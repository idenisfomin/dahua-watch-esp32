#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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

typedef enum {
    DAHUA_RPC2_STAGE_NONE = 0,      /* no failure */
    DAHUA_RPC2_STAGE_ARGUMENTS,
    DAHUA_RPC2_STAGE_CHALLENGE,
    DAHUA_RPC2_STAGE_AUTH,
    DAHUA_RPC2_STAGE_LIST,
    DAHUA_RPC2_STAGE_LOGOUT
} dahua_rpc2_stage_t;

typedef enum {
    DAHUA_RPC2_LOGOUT_NOT_ATTEMPTED = 0, /* no challenge session existed */
    DAHUA_RPC2_LOGOUT_CONFIRMED,         /* reply id 4, result=true */
    DAHUA_RPC2_LOGOUT_UNCONFIRMED        /* transport failure or not true */
} dahua_rpc2_logout_t;

/*
 * Non-secret diagnostics only: no names, realm, random, session or bodies.
 * device_error_code is the numeric error.code of the FIRST rejected reply;
 * its meaning on a given firmware is NOT verified by this project.
 */
typedef struct {
    dahua_rpc2_stage_t failed_stage;
    int snapshot_result;            /* snapshot_result_t, -1 = not parsed */
    bool device_error_present;
    uint32_t device_error_code;
    dahua_rpc2_logout_t logout;
} dahua_rpc2_trace_t;

const char *dahua_rpc2_stage_name(dahua_rpc2_stage_t stage);
const char *dahua_rpc2_logout_name(dahua_rpc2_logout_t logout);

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

/* Same single session; trace (optional) is always fully written. */
dahua_rpc2_result_t dahua_rpc2_read_users_once_traced(
    dahua_rpc2_send_fn send, void *context, const char *username,
    const char *password, users_snapshot_t *output,
    dahua_rpc2_trace_t *trace);
