#include "../ledger.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static p2_retry reserve(p2_record r){p2_retry p={0};p2_retry_init(&p,&r,0,0);assert(p.phase==P2_COOLDOWN);assert(p2_retry_poll(&p,P2_COOLDOWN_MS-1)==P2_NOTHING);assert(p2_retry_poll(&p,P2_COOLDOWN_MS)==P2_STORE);return p;}
int main(void){
 uint8_t old[32],previous[32],next[32],slot[32];p2_record r;
 p2_encode((p2_record){4,4},old);p2_encode((p2_record){3,3},previous);
 p2_encode((p2_record){5,5},next);
 /* Every byte-prefix cut: valid old survives; valid new chosen only complete. */
 for(unsigned n=0;n<=32;++n){
  memcpy(slot,previous,32);memcpy(slot,next,n);
  assert(p2_load(old,slot,&r));assert(r.sequence==4||r.sequence==5);
  p2_retry p=reserve(r);assert(p.phase==P2_PERSISTING);
  assert(p2_retry_ack(&p,true,p.pending,32,P2_COOLDOWN_MS+1)==P2_PERMIT);
  assert(p2_retry_ack(&p,true,p.pending,32,P2_COOLDOWN_MS+1)==P2_NOTHING);
 }
 /* Corrupt each byte, both corrupt, unknown schema, bad sizes. */
 for(unsigned n=0;n<32;++n){memcpy(slot,next,32);slot[n]^=1;assert(!p2_decode(slot,32,&r));assert(p2_load(old,slot,&r)&&r.sequence==4);}
 memset(slot,0,32);assert(!p2_load(slot,slot,&r));assert(!p2_decode(old,31,&r));
 p2_retry bad={0};p2_retry_init(&bad,NULL,0,0);assert(bad.phase==P2_FAULT);
 p2_record base={4,4};
 for(unsigned mode=0;mode<4;++mode){p2_retry p=reserve(base);
  memcpy(slot,p.pending,32);if(mode==1)slot[0]^=1;
  assert(p2_retry_ack(&p,mode!=0,slot,mode==2?31:32,P2_COOLDOWN_MS+(mode==3?2000:1))==P2_NOTHING);
  assert(p.phase==P2_FAULT);assert(p2_retry_ack(&p,true,p.pending,32,p.last)==P2_NOTHING);
 }
 /* Error AFTER successful persistence, and crash before ACK: new record may survive. */
 p2_retry p=reserve(base);memcpy(slot,p.pending,32);
 assert(p2_retry_ack(&p,false,slot,32,P2_COOLDOWN_MS+1)==P2_NOTHING);
 assert(p2_load(old,slot,&r)&&r.sequence==5);p=reserve(r);assert(p.record.sequence==5);
 /* Replay cannot be detected by CRC. It still cannot skip boot cooldown. */
 assert(p2_load(old,previous,&r)&&r.sequence==4);p=reserve(r);
 puts("REPLAY_LIMIT old valid ledger accepted; full boot cooldown still required");
 /* 10,000 outage/recovery authorizations, no permanent six-slot exhaustion. */
 memset(slot,0,32);p2_encode((p2_record){0,0},old);
 for(unsigned i=0;i<10000;++i){
  assert(p2_load(old,slot,&r));p=reserve(r);
  memcpy(i%2?old:slot,p.pending,32);
  assert(p2_retry_ack(&p,true,p.pending,32,P2_COOLDOWN_MS+1)==P2_PERMIT);
  assert(p.record.sequence==i+1&&p.record.failures<=6);
  assert(p2_retry_poll(&p,UINT64_MAX)==P2_NOTHING);
 }
 assert(r.sequence==9999&&r.failures==6);
 p=reserve(base);assert(p2_retry_poll(&p,P2_COOLDOWN_MS+2000)==P2_NOTHING&&p.phase==P2_FAULT);
 p=reserve(base);p2_retry_poll(&p,1);assert(p.phase==P2_FAULT);
 p=(p2_retry){0};p2_retry_init(&p,&base,UINT64_MAX,0);assert(p.phase==P2_FAULT);
 p=(p2_retry){0};p2_record exhausted={UINT64_MAX,6};p2_retry_init(&p,&exhausted,0,0);assert(p.phase==P2_FAULT);
 p=(p2_retry){0};p2_retry_init(&p,&base,0,300000);assert(p.due==2100000);
 p2_retry_init(&p,&base,0,0);assert(p.phase==P2_FAULT);
 printf("P2_LEDGER_PASS cuts=33 corruption_bytes=32 simulated_boots=10000 policy_bytes=%zu\n",sizeof(p));
}
