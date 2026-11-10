#include "observer.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
int main(void){
 observer o={0};assert(observe(&o,O_IP)&&o.ip&&!o.validated);
 observe(&o,O_ACK);assert(!o.validated);
 for(unsigned i=0;i<20000;++i){
  observe(&o,O_CONNECTED);observe(&o,O_IP);observe(&o,O_IP);
  assert(o.link&&o.ip&&!o.validated);
  observe(&o,O_LOST);observe(&o,O_LOST);assert(!o.ip);
  observe(&o,O_DISCONNECTED);assert(!o.link);
 }
 observe(&o,O_ERROR);assert(o.fault);observe(&o,O_IP);assert(!o.ip);
 o=(observer){.seq=UINT32_MAX,.link=true,.ip=true,.validated=true};assert(!observe(&o,O_IP)&&o.fault&&!o.ip&&!o.link&&!o.validated);
 puts("OBSERVER_PASS 120000 events; no correlation or concurrency claim");
}
