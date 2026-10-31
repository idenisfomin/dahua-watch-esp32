#include "model.h"
#include <assert.h>
#include <stdio.h>
static void emit(model_t *m,kind_t k) {post(m,create(m,k,2,true),true);dispatch(m);}
static void recover(model_t *m) {settle(m,true);emit(m,ACK);reconnect(m,true);}
int main(void) {
 model_t m;
 init(&m,true,false);emit(&m,GOT);emit(&m,DISCONNECTED);
 unsigned old=create(&m,GOT,2,true);
 emit(&m,ACK);reconnect(&m,true);
 post(&m,old,true);dispatch(&m);
 assert(m.state==ONLINE && m.epoch==2);
 puts("COUNTEREXAMPLE marker-only: create GOT(epoch=1) -> ACK -> connect(2) -> post old GOT -> FALSE ONLINE");
 for(unsigned recreation=0;recreation<2;++recreation) {
  init(&m,false,recreation!=0);emit(&m,GOT);
  for(unsigned round=0;round<1500;++round) {
   assert(m.state==ONLINE && begin(&m));
   event_t stale={.kind=GOT,.epoch=m.epoch,.tagged=true,.ptr=1,.ip=42};
   emit(&m,DISCONNECTED);emit(&m,DISCONNECTED);
   assert(!begin(&m));recover(&m);assert(m.state==BARRIER_WAIT);
   finish(&m);recover(&m);assert(m.state==CONNECTING);
   m.pending[m.np++]=stale;post(&m,0,true);dispatch(&m);
   assert(!atomic_load(&m.gate));
   stale.kind=LOST;m.pending[m.np++]=stale;post(&m,0,true);dispatch(&m);
   emit(&m,CONNECTED);emit(&m,CONNECTED);emit(&m,GOT);emit(&m,GOT);
   assert(m.state==ONLINE && m.closes==round+1);
  }
  assert(m.connects==1501 && m.life==(recreation?1501:1));
 }
 puts("PASS 3000 successful model recoveries, >30000 dispatched events; same netif/IP");
 init(&m,false,false);emit(&m,LOST);old=create(&m,GOT,2,true);
 emit(&m,ACK);reconnect(&m,true);assert(m.state==BARRIER_WAIT);
 post(&m,old,true);dispatch(&m);recover(&m);assert(m.state==CONNECTING);
 emit(&m,GOT);assert(m.state==ONLINE);
 /* Illegal producer after certified quiet, both before and after ACK. */
 for(unsigned ack=0;ack<2;++ack) {
  init(&m,false,false);emit(&m,LOST);settle(&m,true);
  if(ack)emit(&m,ACK);
  post(&m,create(&m,GOT,2,true),true);assert(m.state==FAULTED);
 }
 init(&m,false,false);post(&m,create(&m,GOT,2,false),true);dispatch(&m);
 assert(m.state==FAULTED);
 for(unsigned cause=0;cause<5;++cause) {
  init(&m,false,false);emit(&m,GOT);emit(&m,LOST);
  if(cause==0)settle(&m,false); /* DHCP/cleanup error */
  if(cause==1)reconnect(&m,false); /* connect/disconnect API error */
  if(cause==2)post(&m,create(&m,ACK,0,true),false); /* post/OOM */
  if(cause==3) {for(unsigned j=0;j<17;++j)post(&m,create(&m,ACK,0,true),true);}
  if(cause==4) {tick(&m,49);assert(m.state==BARRIER_WAIT);tick(&m,50);}
  assert(m.state==FAULTED && !begin(&m));fault(&m);assert(m.closes==1);
 }
 init(&m,false,false);emit(&m,GOT);tick(&m,99);assert(begin(&m));
 finish(&m);tick(&m,100);assert(!begin(&m));
 puts("PASS faults, duplicate close, pending operation, ACK timeout, freshness lease");
 puts("LIMIT: model provenance/quiescence not supplied by ESP-IDF; true concurrent admission unimplemented");
}
