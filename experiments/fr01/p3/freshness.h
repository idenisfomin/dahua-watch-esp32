#ifndef FR01_P3_FRESHNESS_H
#define FR01_P3_FRESHNESS_H
#include <stdbool.h>
#include <stdint.h>

#define P3_ASSOC_TIMEOUT_MS UINT64_C(30000)
#define P3_PROBE_TIMEOUT_MS UINT64_C(10000)
#define P3_LEASE_TIMEOUT_MS UINT64_C(15000)

typedef enum {
    P3_OFFLINE=0, P3_CONNECTING, P3_PROBING, P3_PROVEN, P3_QUARANTINED
} p3_state;

typedef enum {
    P3_HINT_CONNECTED=0, P3_HINT_GOT_IP, P3_HINT_DISCONNECTED,
    P3_HINT_LOST_IP, P3_HINT_STOPPED, P3_HINT_QUEUE_FAULT
} p3_hint_kind;

typedef struct { uint64_t epoch, serial; } p3_ticket;

typedef struct {
    p3_state state;
    uint64_t epoch, serial, last_ms, due_ms;
    bool initialized;
} p3_owner;

/* Caller must zero-initialize exactly once. This does not operate ESP-IDF,
 * perform an authenticator, open the gate, or control actual sockets. */
void p3_init(p3_owner *owner, uint64_t now_ms);
bool p3_begin_attempt(p3_owner *owner, uint64_t now_ms);
void p3_hint(p3_owner *owner, p3_hint_kind hint, uint64_t now_ms);
/* Both Booleans are instantaneous SDK prechecks (AP association and
 * live nonzero IP on an UP interface). They NEVER validate a network. */
bool p3_probe_start(p3_owner *owner, bool associated, bool live_ip,
                    uint64_t now_ms, p3_ticket *out);
/* proof_ok and challenge_ok represent future authenticated adapter checks.
 * Host-provided true values ARE NOT evidence of real TLS authentication. */
bool p3_probe_result(p3_owner *owner, p3_ticket ticket, bool proof_ok,
                     bool challenge_ok, uint64_t now_ms);
bool p3_lease_current(p3_owner *owner, uint64_t now_ms);
void p3_tick(p3_owner *owner, uint64_t now_ms);
#endif
