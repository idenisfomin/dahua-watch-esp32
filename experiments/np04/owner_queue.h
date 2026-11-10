#ifndef DG_NP04_OWNER_QUEUE_H
#define DG_NP04_OWNER_QUEUE_H

#include "../np03/http_worker.h"
#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

/* HOST MODEL ONLY: exactly one event producer and one serialized owner.
 * No ISR, no MPSC, no FreeRTOS scheduler or actual task join. */
#define NP04_CAPACITY 8U
#define NP04_FLAG_WIFI_LOST 1U
#define NP04_FLAG_OVERFLOW  2U
#define NP04_FLAG_FAULT     4U

typedef enum {
    NP04_OK = 0, NP04_EMPTY, NP04_WAIT, NP04_STALE, NP04_BLOCKED,
    NP04_INVALID, NP04_FULL, NP04_QUARANTINED,
    NP04_PUBLISHED, NP04_DROPPED
} np04_status;

typedef enum {
    NP04_JOINED = 1,
    NP04_QUIESCED = 2,
    NP04_DEADLINE = 3
} np04_event_kind;

typedef enum {
    NP04_PROOF_VERIFIED = 0,
    NP04_PROOF_PENDING,
    NP04_PROOF_FAILED
} np04_proof;

typedef struct {
    np04_event_kind kind;
    tp_ticket ticket;
} np04_event;

typedef struct {
    np04_proof (*worker_joined)(void *context, tp_ticket ticket);
    np04_proof (*callbacks_quiesced)(void *context, tp_ticket ticket);
    void *context;
} np04_witness;

typedef struct {
    /* SPSC: producer exclusively writes events[write%CAPACITY]; consumer
     * exclusively reads events[read%CAPACITY]. Cursor writes are release,
     * opposite-side reads acquire. Sticky flags use seq_cst.
     * Initialization occurs BEFORE starting either task. */
    atomic_uint write;
    atomic_uint read;
    atomic_uint sticky;
    np04_event events[NP04_CAPACITY];

    np03_executor *executor; /* non-owning, same lifetime as bus */
    np04_witness witness;
    bool initialized;
    bool owner_busy; /* owner-only reentry detection, NOT a cross-task lock */
} np04_bus;

/* Before threading begins, initialize a zero-initialized bus once. */
np04_status np04_init(np04_bus *bus, np03_executor *executor,
                       np04_witness witness);

/* Producer only (SPSC). Nonblocking; a full queue latches OVERFLOW. */
np04_status np04_post(np04_bus *bus, np04_event event);
/* Separate sticky notifications cannot be lost in a full queue. */
np04_status np04_signal_wifi_lost(np04_bus *bus);
np04_status np04_signal_fault(np04_bus *bus);

/* Serialized owner only. Never call concurrently/reentrantly. */
np04_status np04_owner_step(np04_bus *bus);
np04_status np04_owner_start(np04_bus *bus, uint32_t owner_id,
                             bool external_effect, tp_ticket *ticket);
np04_status np04_owner_run(np04_bus *bus, tp_ticket ticket,
                           const np03_http_backend *backend, void *context);
np04_status np04_owner_publish(np04_bus *bus, tp_ticket ticket);

#endif
