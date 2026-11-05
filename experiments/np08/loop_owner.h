#ifndef DG_NP08_LOOP_OWNER_H
#define DG_NP08_LOOP_OWNER_H

#include "../np06/worker_contract.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#define NP08_STOP 0x80000000U
#define NP08_COUNT 0x7FFFFFFFU

typedef enum {
    NP08_OK=0, NP08_WAIT, NP08_BLOCKED, NP08_INVALID,
    NP08_STALE, NP08_QUARANTINED, NP08_RETIRED
} np08_status;
typedef enum {
    NP08_ZERO=0, NP08_READY, NP08_REGISTERED, NP08_STOPPED,
    NP08_UNREGISTERED, NP08_DONE, NP08_FAILED
} np08_phase;

typedef struct {
    tp_ticket ticket;
    bool held;  /* Per-producer stack token, cannot be reused concurrently. */
} np08_lease;

typedef struct {
    atomic_uint phase;
    atomic_uint leases;   /* NP08_STOP | active post-to-loop lease refs */
    np06_session *session; /* non-owning; boot-lifetime, no reset */
    tp_ticket ticket;
    bool initialized;      /* write before tasks begin; immutable */
    bool dispatching;      /* owner-only, not a cross-thread lock */
} np08_owner;

np08_status np08_init(np08_owner *o,np06_session *session,tp_ticket t);
np08_phase np08_get_phase(const np08_owner *o);
uint32_t np08_lease_count(const np08_owner *o);
/* Owner-only after SDK custom-loop create+register attempt. */
np08_status np08_owner_registered(np08_owner *o,tp_ticket t,bool ok);
/* Task producers only, NO ISR, no direct SDK handle access. */
np08_status np08_begin_post(np08_owner *o,tp_ticket t,np08_lease *lease);
np08_status np08_end_post(np08_owner *o,np08_lease *lease,bool sdk_ok);
np08_status np08_signal_fault(np08_owner *o,tp_ticket t);
/* Serialized owner only. May not be called by another owner/task. */
np08_status np08_owner_dispatch_begin(np08_owner *o,tp_ticket t);
np08_status np08_owner_dispatch_end(np08_owner *o,tp_ticket t,bool sdk_ok);
np08_status np08_owner_stop(np08_owner *o,tp_ticket t);
np08_status np08_owner_can_unregister(np08_owner *o,tp_ticket t);
np08_status np08_owner_unregistered(np08_owner *o,tp_ticket t,bool sdk_ok);
np08_status np08_owner_retire(np08_owner *o,tp_ticket t,bool sdk_ok);
#endif
