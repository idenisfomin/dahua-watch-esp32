#pragma once
#include <stdbool.h>
#include <stdint.h>
#define P2_SLOTS 8U
#define P2_DRAIN_MS UINT64_C(5000)
typedef enum { D_CLOSED=0,D_OPEN,D_DRAINING,D_DRAINED,D_BLOCKED } d_state;
typedef struct {uint64_t epoch,serial;unsigned slot;} d_ticket;
typedef struct {bool live,cancel_sent;uint64_t serial;} d_slot;
typedef struct {bool initialized;d_state state;uint64_t epoch,serial,last,due;unsigned active;d_slot slots[P2_SLOTS];} p2_drain;
/* Zero initialize once before d_init. Single serialized owner; no SDK calls. Model proof=true is an unimplemented
 * external precondition, never a GOT_IP/ACK. No real firmware gate is opened. */
void d_init(p2_drain *);
bool d_open(p2_drain *,bool proof,uint64_t now);
bool d_admit(p2_drain *,d_ticket *,uint64_t now);
void d_revoke(p2_drain *,uint64_t now);
bool d_cancel_next(p2_drain *,d_ticket *,uint64_t now);
/* success requires adapter to have retired ALL socket/TLS/RPC resources. */
void d_complete(p2_drain *,d_ticket,bool success,uint64_t now);
void d_tick(p2_drain *,uint64_t now);
void d_error(p2_drain *);
