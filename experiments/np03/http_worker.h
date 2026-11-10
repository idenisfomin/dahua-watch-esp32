#ifndef DG_NP03_HTTP_WORKER_H
#define DG_NP03_HTTP_WORKER_H

#include "../np02/executor_evidence.h"
#include <stdbool.h>
#include <stdint.h>

/* Isolated, single-owner, one-shot HTTP worker control.  This is not a
 * FreeRTOS worker and does not implement interruption/cancellation. */
typedef enum {
    NP03_OK = 0,
    NP03_AWAIT_EXTERNAL_PROOFS,
    NP03_WAIT,
    NP03_BLOCKED,
    NP03_INVALID,
    NP03_STALE,
    NP03_REJECT,
    NP03_QUARANTINED,
    NP03_PUBLISHED,
    NP03_DROPPED
} np03_status;

typedef struct {
    void *(*init)(void *context);
    int (*perform)(void *context, void *handle);
    tp_outcome (*classify)(void *context, void *handle);
    int (*close)(void *context, void *handle);
    int (*cleanup)(void *context, void *handle);
} np03_http_backend;

typedef enum {
    NP03_SLOT_FREE = 0,
    NP03_SLOT_BOUND,
    NP03_SLOT_RUNNING,
    NP03_SLOT_CLEANED,
    NP03_SLOT_JOINED,
    NP03_SLOT_QUIESCED
} np03_slot_phase;

typedef struct {
    tp_ticket ticket;
    np03_slot_phase phase;
} np03_slot;

typedef struct {
    np02_gate *gate; /* non-owning, must be boot-long and serialized */
    np03_slot slots[TP_MAX_OPS];
    bool initialized;
    bool busy;       /* detects synchronous re-entry during a backend call */
} np03_executor;

/* Caller provides a zero-initialized executor and initialized offline gate. */
np03_status np03_init(np03_executor *ex, np02_gate *gate);

/* A matching ticket must already have been admitted by NP-01 and attached to
 * NP-02; no backend handle is created by bind. No raw slot pointers escape. */
np03_status np03_bind(np03_executor *ex, tp_ticket ticket);

/* Backend calls run synchronously and on a single serialized owner only.
 * An initialized non-NULL handle receives close+cleanup exactly once each.
 * The backend MUST NOT call back into the executor; reentry quarantines.
 * On success it leaves NP-02 waiting for EXTERNAL worker/callback evidence. */
np03_status np03_run_once(np03_executor *ex, tp_ticket ticket,
                          const np03_http_backend *backend, void *context);

/* These accept HOST-SUPPLIED assertions only, not real RTOS proofs. */
np03_status np03_worker_joined(np03_executor *ex, tp_ticket ticket,
                               bool externally_confirmed);
np03_status np03_callbacks_quiesced(np03_executor *ex, tp_ticket ticket,
                                    bool externally_confirmed);
np03_status np03_publish(np03_executor *ex, tp_ticket ticket);

/* Serialized Wi-Fi loss propagation; no real cancellation. */
np03_status np03_wifi_lost(np03_executor *ex);

#endif
