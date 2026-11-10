#ifndef FR01_P5_OWNER_H
#define FR01_P5_OWNER_H
#include "../p4/coordinator.h"
#include <stdbool.h>
#include <stdint.h>

/* Host-only single-owner core: no SDK, sockets, calls to esp_wifi_connect,
 * authentication or actual resource cancellation. Caller zero-initializes. */
#define P5_ACK_TIMEOUT_MS UINT64_C(2000)
#define P5_MAX_RETRY_MS UINT64_C(60000)
typedef enum {
    P5_IDLE=0, P5_WAIT_RETRY, P5_CONNECT_OUTSTANDING, P5_CONNECTING,
    P5_ACTIVE, P5_DRAIN, P5_FAULT
} p5_state;
typedef enum {
    P5_NONE=0, P5_CONNECT_INTENT, P5_CANCEL_INTENT, P5_FAULT_INTENT
} p5_action_kind;
typedef struct { p5_action_kind kind; d_ticket ticket; } p5_action;
typedef struct {
    p4_coord model;
    uint64_t last_ms, retry_due, ack_due;
    uint32_t attempts;
    bool initialized, wanted, retry_scheduled, awaiting_ack, fatal;
} p5_owner;

void p5_init(p5_owner *o,uint64_t now);
bool p5_request(p5_owner *o,uint64_t now);
void p5_hint(p5_owner *o,p3_hint_kind hint,uint64_t now);
p5_action p5_poll(p5_owner *o,uint64_t now);
/* accepted==true is ONLY acknowledgement of a command, not link/IP/proof. */
void p5_connect_ack(p5_owner *o,bool accepted,uint64_t now);
bool p5_probe_start(p5_owner *o,bool ap,bool ip,uint64_t now,p3_ticket *out);
bool p5_probe_result(p5_owner *o,p3_ticket ticket,bool auth,bool challenge,uint64_t now);
bool p5_admit(p5_owner *o,bool ap,bool ip,uint64_t now,d_ticket *out);
void p5_complete(p5_owner *o,d_ticket ticket,bool success,uint64_t now);
p5_state p5_status(const p5_owner *o);
#endif
