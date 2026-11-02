#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Offline candidate only. One owner, one initialized object per actual boot.
 * No SDK/storage/reboot/transport calls; a returned action is NOT executed here.
 * trusted ledger requires an external crash-safe backend, not an event ACK. */
#define FR01_MAX_ATTEMPTS 6U
#define FR01_PERSIST_TIMEOUT_MS UINT64_C(2000)
#define FR01_IP_TIMEOUT_MS UINT64_C(30000)
#define FR01_DRAIN_TIMEOUT_MS UINT64_C(5000)

typedef enum {
    FR01_SAFE_OFFLINE = 0, FR01_RESERVE, FR01_RETRY_WAIT,
    FR01_CONNECTING, FR01_IP_UNVERIFIED, FR01_RECOVERING,
    FR01_REBOOT_REQUESTED
} fr01_state;
typedef enum { FR01_NONE = 0, FR01_PERSIST, FR01_CONNECT, FR01_REBOOT } fr01_action;
typedef enum {
    FR01_TICK = 0, FR01_PERSIST_OK, FR01_PERSIST_ERROR,
    FR01_CONNECT_OK, FR01_CONNECT_ERROR, FR01_CONNECTED, FR01_GOT_IP,
    FR01_LOST_IP, FR01_DISCONNECTED, FR01_NO_AP, FR01_AUTH_FAILURE,
    FR01_STOP, FR01_CRITICAL_ERROR, FR01_DRAIN_OK, FR01_DRAIN_ERROR,
    FR01_MARKER_ACK
} fr01_event;
typedef struct { bool trusted; uint32_t consumed; } fr01_ledger;
typedef struct {
    fr01_state state;
    uint32_t reserved;
    uint32_t delay_ms;
    uint64_t last_ms, due_ms;
    bool initialized, call_confirmed, link_seen, ip_seen;
} fr01_policy;

/* Caller must zero initialize once. initial ledger is never reset by this API.
 * PERSIST requests durable reservation of p->reserved BEFORE a connect permit.
 * rng_sample is a test input; no claim of cryptographic/unbiased randomness. */
fr01_action fr01_policy_init(fr01_policy *, fr01_ledger, uint64_t now_ms,
                            uint32_t rng_sample);
fr01_action fr01_policy_step(fr01_policy *, fr01_event, uint64_t now_ms);
