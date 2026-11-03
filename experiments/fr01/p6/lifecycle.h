#ifndef FR01_P6_LIFECYCLE_H
#define FR01_P6_LIFECYCLE_H
#include "../p5/rtos_bridge.h"

#define P6_PERIOD_MS UINT64_C(100)
#define P6_MAX_GAP_MS UINT64_C(250)

/* All methods except producer p5_rtos_post are single-owner only.
 * Resource objects are MODELS; none represent actual socket handles. */
typedef struct {
    bool live;
    bool cancel_sent;
    d_ticket ticket;
} p6_mock_slot;

typedef struct {
    p5_rtos bridge;
    p6_mock_slot resources[P2_SLOTS];
    uint64_t last_observed_ms;
    unsigned active;
    bool initialized;
    bool observed;
    bool terminal;
} p6_runtime;

bool p6_init(p6_runtime *r,uint64_t now);
p5_action p6_step(p6_runtime *r,uint64_t now);
bool p6_mock_admit(p6_runtime *r,bool ap,bool ip,uint64_t now,d_ticket *out);
/* "released" must reflect actual resource retirement in a FUTURE adapter.
 * Here it is supplied by a host test only; it is never a socket proof. */
bool p6_mock_retire(p6_runtime *r,d_ticket t,bool released,uint64_t now);
#endif
