/* Independent review checks: bounded prefixes, not a second controller.
 * Inputs/assertions derive from the written oracle; no SDK or hardware calls. */
#include "../drain.h"
#include "../ledger.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned long checked;
static void explore(p2_drain d,d_ticket latest,d_ticket stale,unsigned depth){
 if(!depth)return;
 for(unsigned op=0;op<9;op++){
  p2_drain next=d;d_ticket t=latest,old=stale;
  switch(op){
   case 0:(void)d_open(&next,true,next.last);break;
   case 1:if(d_admit(&next,&t,next.last))old=latest;break;
   case 2:d_revoke(&next,next.last);break;
   case 3:{d_ticket c;(void)d_cancel_next(&next,&c,next.last);break;}
   case 4:d_complete(&next,t,true,next.last);break;
   case 5:d_complete(&next,old,true,next.last);break;
   case 6:d_error(&next);break;
   case 7:d_tick(&next,next.last+P2_DRAIN_MS);break;
   case 8:d_complete(&next,t,false,next.last);break;
  }
  unsigned live=0;for(unsigned k=0;k<P2_SLOTS;k++)live+=next.slots[k].live;
  assert(next.active==live&&live<=P2_SLOTS);
  if(d.state==D_BLOCKED)assert(next.state==D_BLOCKED);
  if(next.state==D_DRAINED)assert(!next.active);
  if(op==1&&d.state!=D_OPEN)assert(next.active==d.active);
  ++checked;explore(next,t,old,depth-1);
 }
}
int main(void){
 p2_drain d={0};d_init(&d);d_ticket none={0};explore(d,none,none,6);
 printf("INDEPENDENT_DRAIN_PREFIXES_PASS %lu initialized-state transitions\n",checked);
 d=(p2_drain){0};d_error(&d);assert(d.state==D_BLOCKED);d_init(&d);
 assert(d.state==D_BLOCKED);assert(!d_open(&d,true,0));
 puts("PREINIT_ERROR_REGRESSION_PASS BLOCKED remains sticky");
 uint8_t a[32],b[32];p2_record out;
 p2_encode((p2_record){5,5},a);p2_encode((p2_record){5,4},b);assert(!p2_load(a,b,&out));
 p2_encode((p2_record){3,3},b);assert(!p2_load(a,b,&out));
 p2_encode((p2_record){4,4},b);assert(p2_load(a,b,&out)&&out.sequence==5);
 p2_encode((p2_record){6,6},b);assert(p2_load(a,b,&out)&&out.sequence==6);
 assert(p2_load(a,a,&out)&&out.sequence==5);
 p2_retry p={0};p2_retry_init(&p,&out,100,300000);assert(p2_retry_poll(&p,2100099)==P2_NOTHING);assert(p2_retry_poll(&p,2100100)==P2_STORE);
 assert(p2_retry_ack(&p,true,p.pending,32,2102099)==P2_PERMIT);
 puts("INDEPENDENT_LEDGER_BOUNDARIES_PASS");
}
