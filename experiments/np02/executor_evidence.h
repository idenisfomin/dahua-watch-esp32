#ifndef DG_NP02_EXECUTOR_EVIDENCE_H
#define DG_NP02_EXECUTOR_EVIDENCE_H

#include "../np01/transport_owner.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * Synthetic single-owner evidence gate. NO network, SDK, FreeRTOS, or TLS.
 * The future platform executor MUST prove every assertion before sending it.
 */
typedef enum {
    NP02_OK = 0,
    NP02_WAIT,
    NP02_BLOCKED,
    NP02_INVALID,
    NP02_STALE,
    NP02_REJECT,
    NP02_EMPTY,
    NP02_PUBLISHED,
    NP02_DROPPED,
    NP02_QUARANTINED
} np02_status;

typedef enum {
    NP02_IO_RETURN = 0,
    NP02_CLOSE_OK,
    NP02_CLEANUP_OK,
    NP02_WORKER_EXITED,
    NP02_CALLBACKS_QUIESCED,
    NP02_STAGES
} np02_stage;

typedef struct {
    tp_ticket ticket;
    tp_outcome outcome;
    uint8_t next_stage;
    bool live;
    bool cancel_issued;
    bool cancel_accepted;
} np02_job;

typedef struct {
    tp_owner *owner;        /* non-owning; remains live for whole gate lifetime */
    np02_job jobs[TP_MAX_OPS];
    uint8_t active_count;
    bool initialized;
} np02_gate;

/* Requires ZERO initialized storage; owner must have been initialized, offline,
 * with zero active jobs. Re-init is blocked. All calls must be serialized. */
np02_status np02_init(np02_gate *gate, tp_owner *owner);

/* A ticket must be attached immediately after tp_start, BEFORE real I/O. */
np02_status np02_attach(np02_gate *gate, tp_ticket ticket);

/* Synchronous, model-only admission gate. No I/O cancellation occurs. */
np02_status np02_wifi_lost(np02_gate *gate);
np02_status np02_cancel_next(np02_gate *gate, tp_ticket *ticket);
np02_status np02_cancel_result(np02_gate *gate, tp_ticket ticket,
                               bool dispatch_accepted);

/* Stages MUST occur in exact documented order. passed=false or any
 * invalid/out-of-order event for a live ticket -> sticky quarantine.
 * For stages other than IO_RETURN outcome MUST be TP_KNOWN_SUCCESS as sentinel.
 */
np02_status np02_evidence(np02_gate *gate, tp_ticket ticket,
                          np02_stage stage, bool passed,
                          tp_outcome outcome);

/* Cannot publish until all stages recorded. Publication is NOT retry. */
np02_status np02_publish(np02_gate *gate, tp_ticket ticket);

/* Explicit error/deadline supplied by FUTURE owner clock/witness; this
 * code does not implement timers or prove resource retirement. */
np02_status np02_deadline(np02_gate *gate, tp_ticket ticket);
np02_status np02_witness_error(np02_gate *gate, tp_ticket ticket);

/* For a LOST/OVERFLOWED event whose ticket cannot be recovered.
 * Only the serialized owner may invoke this. A future callback producer
 * must deliver a separate sticky overflow indicator to the owner. */
np02_status np02_global_fault(np02_gate *gate);

#endif
