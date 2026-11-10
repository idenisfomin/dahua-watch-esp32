#ifndef FR01_P4_COORDINATOR_H
#define FR01_P4_COORDINATOR_H
#include "../p2/drain.h"
#include "../p3/freshness.h"

/* Host-only, single serialized owner. Zero-initialize exactly once.
 * P4 does not authenticate anything, perform network I/O, open real
 * transport gates, or guarantee prompt delivery of physical loss. */
typedef struct {
    p3_owner freshness;
    p2_drain drain;
    bool initialized;
} p4_coord;

void p4_init(p4_coord *owner, uint64_t now);
bool p4_begin(p4_coord *owner, uint64_t now);
void p4_hint(p4_coord *owner, p3_hint_kind hint, uint64_t now);
bool p4_probe_start(p4_coord *owner, bool associated, bool live_ip,
                    uint64_t now, p3_ticket *out);
bool p4_probe_result(p4_coord *owner, p3_ticket ticket,
                     bool proof_ok, bool challenge_ok, uint64_t now);
/* The prechecks are test-only input; NOT trusted network authentication. */
bool p4_admit(p4_coord *owner, bool associated, bool live_ip,
              uint64_t now, d_ticket *out);
bool p4_cancel_next(p4_coord *owner, uint64_t now, d_ticket *out);
/* success=true requires external actual ALL-resource completion proof. */
void p4_complete(p4_coord *owner, d_ticket ticket, bool success,
                 uint64_t now);
void p4_tick(p4_coord *owner, uint64_t now);
#endif
