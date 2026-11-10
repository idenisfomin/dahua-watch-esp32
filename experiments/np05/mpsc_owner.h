#ifndef DAHUA_NP05_MPSC_OWNER_H
#define DAHUA_NP05_MPSC_OWNER_H

#include "../np04/owner_queue.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define NP05_CAPACITY 8U
#define NP05_STICKY_WIFI 1U
#define NP05_STICKY_OVERFLOW 2U
#define NP05_STICKY_FAULT 4U

typedef enum {
    NP05_OK = 0, NP05_EMPTY, NP05_WAIT, NP05_STALE, NP05_BLOCKED,
    NP05_INVALID, NP05_FULL, NP05_QUARANTINED,
    NP05_PUBLISHED, NP05_DROPPED
} np05_status;

typedef enum { NP05_SEND_OK, NP05_SEND_FULL, NP05_SEND_FAULT } np05_send_result;
typedef enum { NP05_RECV_OK, NP05_RECV_EMPTY, NP05_RECV_FAULT } np05_recv_result;

typedef struct {
    np05_send_result (*send_zero_wait)(void *context, const np04_event *event);
    np05_recv_result (*recv_zero_wait)(void *context, np04_event *out);
    void *context;
} np05_queue_backend;

typedef struct {
    np04_bus *spsc; /* sole owner-side producer to NP-04 */
    np05_queue_backend queue;
    atomic_uint sticky;
    bool initialized; /* immutable after init; no concurrent teardown */
    bool owner_busy;  /* owner only; not a mutex or task-ID check */
} np05_mailbox;

/* Initialize before any producer starts; no reinit/teardown path. */
np05_status np05_init(np05_mailbox *m, np04_bus *spsc,
                      np05_queue_backend backend);

/* Task producers only; nonblocking. NOT ISR-safe. */
np05_status np05_post(np05_mailbox *m, np04_event event);
np05_status np05_signal_wifi_lost(np05_mailbox *m);
np05_status np05_signal_fault(np05_mailbox *m);

/* A single serialized owner ONLY. Returns one event outcome per call. */
np05_status np05_owner_pump(np05_mailbox *m);
np05_status np05_owner_start(np05_mailbox *m, uint32_t owner_id,
                             bool external_effect, tp_ticket *ticket);
np05_status np05_owner_run(np05_mailbox *m, tp_ticket ticket,
                           const np03_http_backend *backend, void *context);
np05_status np05_owner_publish(np05_mailbox *m, tp_ticket ticket);

#endif
