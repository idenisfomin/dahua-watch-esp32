#ifndef DG_NP06_WORKER_CONTRACT_H
#define DG_NP06_WORKER_CONTRACT_H

#include "../np01/transport_owner.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define NP06_STOP_MASK 0x80000000U
#define NP06_COUNT_MASK 0x7FFFFFFFU
#define NP06_MAX_DEADLINE 0x7FFFFFFFU

typedef enum {
    NP06_OK = 0, NP06_WAIT, NP06_BLOCKED, NP06_INVALID, NP06_STALE,
    NP06_REJECT, NP06_QUARANTINED, NP06_ELIGIBLE
} np06_result;

typedef enum {
    NP06_EMPTY = 0, NP06_BOUND = 1, NP06_ACTIVE = 2,
    NP06_PARKED = 3, NP06_RELEASE_CANDIDATE = 4,
    NP06_DEAD = 5
} np06_phase;

typedef enum {
    NP06_PROBE_PENDING = 0, NP06_PROBE_VERIFIED = 1,
    NP06_PROBE_FAILED = 2
} np06_probe_result;

typedef struct {
    np06_probe_result (*worker_no_refs)(void *context, tp_ticket ticket);
    np06_probe_result (*callbacks_unregistered)(void *context, tp_ticket ticket);
    void *context;
} np06_probes;

/* One-shot and boot-lifetime. Zero initialized storage before np06_init.
 * This struct MUST remain allocated even in quarantine: late callbacks may
 * still access the refcount gate. The real IDF port provides no verified
 * platform witnesses and does not wire NP03 WORKER_EXITED. */
typedef struct {
    atomic_uint phase;
    atomic_uint callback_word;  /* STOP bit | active refcount */
    bool initialized;           /* immutable after launch; init single owner */
    tp_ticket ticket;           /* immutable after bound */
    uint32_t start_tick;        /* monotonic modulo 32-bit */
    uint32_t deadline_ticks;    /* 1..INT32_MAX */
} np06_session;

np06_result np06_init(np06_session *session);
np06_result np06_bind(np06_session *session, tp_ticket ticket,
                      uint32_t now_tick, uint32_t budget_ticks);

/* Worker only: exact ticket. 'PARKED' means worker callback completed;
 * NOT a FreeRTOS task exit, nor proof of resource retirement. */
np06_result np06_worker_begin(np06_session *session, tp_ticket ticket);
np06_result np06_worker_park(np06_session *session, tp_ticket ticket);

/* Any registered callback first acquires the gate and releases on exit.
 * No callbacks may dereference operation resources without a live ref. */
np06_result np06_callback_enter(np06_session *session, tp_ticket ticket);
np06_result np06_callback_leave(np06_session *session, tp_ticket ticket);

/* Single serialized owner ONLY. stop is cooperative, not vTaskDelete.
 * deadline is polled; no hardware alarm and no unblock guarantee. */
np06_result np06_owner_stop(np06_session *session, tp_ticket ticket);
np06_result np06_owner_deadline(np06_session *session, tp_ticket ticket,
                               uint32_t now_tick);
np06_result np06_owner_verify(np06_session *session, tp_ticket ticket,
                              np06_probes probes);

np06_phase np06_get_phase(const np06_session *session);
uint32_t np06_callback_count(const np06_session *session);
#endif
