#include "model.h"
#include <assert.h>
#include <string.h>
static void block(model_t *m) {
 if(atomic_exchange(&m->gate,false)) ++m->closes;
}
void fault(model_t *m) { block(m);m->state=FAULTED; }
void init(model_t *m,bool weak,bool recreate) {
 memset(m,0,sizeof(*m));atomic_init(&m->gate,false);
 m->state=CONNECTING;m->epoch=1;m->life=1;m->connects=1;
 m->weak=weak;m->recreate=recreate;m->deadline=50;
}
unsigned create(model_t *m,kind_t k,unsigned producer,bool tagged) {
 assert(m->np<32);
 unsigned i=m->np++;
 m->pending[i]=(event_t){.kind=k,.epoch=m->epoch,.producer=producer,
 .ptr=1,.ip=42,.born=m->now,.tagged=tagged};return i;
}
void post(model_t *m,unsigned i,bool ok) {
 assert(i<m->np);event_t e=m->pending[i];
 memmove(m->pending+i,m->pending+i+1,(--m->np-i)*sizeof(e));
 if(!ok || m->nq==16) {fault(m);return;}
 /* Producer revocation is a model contract, NOT a real SDK facility. */
 if(!m->weak && m->quiet && e.kind!=ACK) {fault(m);return;}
 e.posted=m->now;m->queue[m->nq++]=e;
}
void dispatch(model_t *m) {
 if(!m->nq)return;
 event_t e=m->queue[0];memmove(m->queue,m->queue+1,--m->nq*sizeof(e));
 e.delivered=m->now;
 if(m->state==FAULTED)return;
 if(!m->weak && (!e.tagged || e.epoch!=m->epoch)) {
  if(!e.tagged)fault(m);
  return;
 }
 switch(e.kind) {
 case CONNECTED: break;
 case GOT:
  if(m->state==CONNECTING && m->now<m->deadline) {
   m->state=ONLINE;m->lease=m->now+100;atomic_store(&m->gate,true);
  } break;
 case LOST: case DISCONNECTED:
  if(m->state==ONLINE || m->state==CONNECTING) {
   block(m);m->state=BARRIER_WAIT;m->deadline=m->now+50;
   m->quiet=m->dhcp=m->ack=false;
  } break;
 case ACK:
  if(m->state==BARRIER_WAIT) m->ack=true;
  break;
 }
}
void settle(model_t *m,bool ok) {
 if(!ok){fault(m);return;}
 if(m->np || m->nq || m->operations)return;
 m->quiet=true;m->dhcp=true;
}
void reconnect(model_t *m,bool ok) {
 if(m->state!=BARRIER_WAIT)return;
 if(m->now>=m->deadline || !ok){fault(m);return;}
 if(!m->ack || (!m->weak && (!m->quiet || !m->dhcp || m->np || m->nq || m->operations)))return;
 m->state=ALLOWED;
 ++m->epoch;++m->connects;if(m->recreate)++m->life;
 m->quiet=false;m->state=CONNECTING;m->deadline=m->now+50;
}
void tick(model_t *m,uint64_t t) {
 assert(t>=m->now);m->now=t;
 if(((m->state==CONNECTING || m->state==BARRIER_WAIT)&&t>=m->deadline)
 ||(m->state==ONLINE&&t>=m->lease))fault(m);
}
/* Deterministic linearization model: begin/finish are owner-serialized.
 * Atomic gate alone does NOT implement concurrent admission+close in C. */
bool begin(model_t *m) {
 if(!atomic_load(&m->gate))return false;
 ++m->operations;return true;
}
void finish(model_t *m) {assert(m->operations);--m->operations;}
