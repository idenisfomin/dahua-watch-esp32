#ifndef BARRIER_MODEL_H
#define BARRIER_MODEL_H
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
typedef enum { CONNECTING, ONLINE, BARRIER_WAIT, ALLOWED, FAULTED } state_t;
typedef enum { CONNECTED, GOT, LOST, DISCONNECTED, ACK } kind_t;
typedef struct { kind_t kind; unsigned epoch,producer,ptr,ip; uint64_t born,posted,delivered; bool tagged; } event_t;
typedef struct {
 state_t state; unsigned epoch,life,closes,connects,operations;
 bool weak,recreate,quiet,dhcp,ack; uint64_t now,deadline,lease;
 atomic_bool gate;
 event_t pending[32],queue[16]; unsigned np,nq;
} model_t;
void init(model_t *,bool,bool);
unsigned create(model_t *,kind_t,unsigned,bool);
void post(model_t *,unsigned,bool);
void dispatch(model_t *);
void settle(model_t *,bool);
void reconnect(model_t *,bool);
void tick(model_t *,uint64_t);
void fault(model_t *);
bool begin(model_t *);
void finish(model_t *);
#endif
