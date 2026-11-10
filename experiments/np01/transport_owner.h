#ifndef DG_NP01_TRANSPORT_OWNER_H
#define DG_NP01_TRANSPORT_OWNER_H

#include <stdbool.h>
#include <stdint.h>

/* Host-only, single-threaded owner model. Never call directly from callbacks
 * on other tasks. Not a socket/TLS driver and not production firmware. */
#define TP_MAX_OPS 8U

typedef enum {
    TP_OFFLINE = 0, TP_ONLINE, TP_DRAINING, TP_QUARANTINED
} tp_state;
typedef enum {
    TP_OK = 0, TP_BLOCKED, TP_INVALID, TP_STALE, TP_EMPTY,
    TP_ACCEPTED, TP_DROPPED, TP_QUARANTINED_RESULT
} tp_result;
typedef enum {
    TP_KNOWN_SUCCESS = 0, TP_KNOWN_NO_EFFECT, TP_AMBIGUOUS
} tp_outcome;

typedef struct {
    uint64_t epoch;
    uint64_t serial;
    uint32_t owner_id;
} tp_ticket;

typedef struct {
    tp_ticket ticket;
    bool live;
    bool cancel_issued;
    bool external_effect;
} tp_slot;

typedef struct {
    tp_state state;
    uint64_t epoch;
    uint64_t serial;
    uint8_t active_count;
    bool initialized;
    tp_slot slots[TP_MAX_OPS];
} tp_owner;

/* Initialize a ZERO-INITIALIZED owner exactly once per real boot.
 * A second call on an initialized owner is blocked; never memset an
 * initialized owner to bypass quarantine or a pending drain. */
tp_result tp_init(tp_owner *owner);

/* verified_ready MUST come from a future independent network/transport owner;
 * GOT_IP / CONNECTED events alone are NOT enough. */
tp_result tp_activate(tp_owner *owner, bool verified_ready);
tp_result tp_start(tp_owner *owner, uint32_t owner_id,
                   bool external_effect, tp_ticket *ticket);
bool tp_can_send(const tp_owner *owner, tp_ticket ticket);

/* Synchronously blocks new admissions; does NOT cancel real I/O. */
tp_result tp_wifi_lost(tp_owner *owner);
/* Each returned ticket is a one-shot cancellation INTENT, not proof of close. */
tp_result tp_take_cancel(tp_owner *owner, tp_ticket *ticket);

/* retired=true is supplied by caller and must eventually be established by
 * verified task termination + resource cleanup + callback quiescence.
 * Host tests only simulate that proof. Ambiguous outcomes quarantine. */
tp_result tp_finish(tp_owner *owner, tp_ticket ticket,
                    tp_outcome outcome, bool retired);
tp_result tp_timeout(tp_owner *owner, tp_ticket ticket);
tp_result tp_cancel_failed(tp_owner *owner, tp_ticket ticket);

#endif
