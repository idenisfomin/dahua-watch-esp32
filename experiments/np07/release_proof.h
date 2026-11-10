#ifndef DG_NP07_RELEASE_PROOF_H
#define DG_NP07_RELEASE_PROOF_H

#include "../np06/worker_contract.h"
#include "../np03/http_worker.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

/* Append-only evidence bits; NEVER a hardware release certificate. */
#define NP07_INIT_CREATED        0x0001U
#define NP07_APPLICATION_OK      0x0002U
#define NP07_CLOSE_ATTEMPTED     0x0004U
#define NP07_CLOSE_OK            0x0008U
#define NP07_CLEANUP_ATTEMPTED   0x0010U
#define NP07_CLEANUP_OK          0x0020U
#define NP07_NP03_RUN_OK         0x0040U
#define NP07_UNREGISTERED        0x0080U
#define NP07_CALLBACKS_DRAINED   0x0100U
#define NP07_FATAL              0x80000000U

#define NP07_HTTP_REQUIRED (NP07_INIT_CREATED | NP07_APPLICATION_OK | \
    NP07_CLOSE_ATTEMPTED | NP07_CLOSE_OK | NP07_CLEANUP_ATTEMPTED | \
    NP07_CLEANUP_OK | NP07_NP03_RUN_OK)

typedef enum {
    NP07_OK=0, NP07_WAIT, NP07_INVALID, NP07_BLOCKED,
    NP07_STALE, NP07_QUARANTINED, NP07_ELIGIBLE
} np07_status;

/* Boot-lifetime one-shot. No cleanup/reset function; caller MUST NOT free
 * while any callback/worker may reference it. One HTTP worker and one
 * serialized owner only; no ISR or multi-owner support. */
typedef struct {
    np06_session *session;    /* immutable and non-owning */
    tp_ticket ticket;         /* exact immutable epoch/serial/owner */
    atomic_uint evidence;     /* atomic publication, sticky FATAL */
    bool armed;               /* published before any task begins */
} np07_release;

/* Initialize exactly once after matching NP06 session BOUND. */
np07_status np07_arm(np07_release *r, np06_session *session, tp_ticket ticket);

/* Synthetic worker / owner evidence entrypoints. Never call these to
 * assert a real SDK cleanup or platform callback barrier without proof. */
np07_status np07_note_created(np07_release *r, tp_ticket ticket);
np07_status np07_note_application(np07_release *r, tp_ticket ticket,
                                   tp_outcome outcome);
np07_status np07_note_close(np07_release *r, tp_ticket ticket, bool ok);
np07_status np07_note_cleanup(np07_release *r, tp_ticket ticket, bool ok);
np07_status np07_note_run(np07_release *r, tp_ticket ticket,
                          np03_status result);
np07_status np07_note_unregistered(np07_release *r, tp_ticket ticket,
                                   bool sdk_ok);
np07_status np07_note_barrier(np07_release *r, tp_ticket ticket,
                              bool externally_proved);
np07_status np07_fault(np07_release *r, tp_ticket ticket);
np07_status np07_owner_verify(np07_release *r, tp_ticket ticket);
unsigned np07_evidence(const np07_release *r);

/* Independent host-visible probe adapters used by NP06.
 * No automatic mapping to NP03 WORKER_EXITED or NP03 publish. */
np06_probe_result np07_worker_no_refs(void *context, tp_ticket ticket);
np06_probe_result np07_callbacks_quiesced(void *context, tp_ticket ticket);

/* NP03 instrumented HTTP wrapper used only with synthetic backend.
 * Caller must inspect/record the exact NP03 run result separately.
 * The delegate owns and ultimately disposes of the HTTP handle. */
typedef struct {
    np07_release *ledger;
    tp_ticket ticket;
    np03_http_backend delegate;
    void *delegate_context;
} np07_http_trace;
const np03_http_backend *np07_trace_backend(void);

#endif
