#include "ledger.h"
#include <string.h>
static void put32(uint8_t *p, uint32_t v){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t get32(const uint8_t *p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=(uint32_t)p[i]<<(8*i);return v;}
static uint32_t crc(const uint8_t *p,size_t n){uint32_t v=UINT32_MAX;while(n--){v^=*p++;for(unsigned i=0;i<8;++i)v=(v>>1)^((v&1)?UINT32_C(0xedb88320):0);}return ~v;}
void p2_encode(p2_record r,uint8_t out[P2_RECORD_BYTES]){
 memset(out,0,P2_RECORD_BYTES);put32(out,UINT32_C(0x50324c47));put32(out+4,1);
 put32(out+8,(uint32_t)r.sequence);put32(out+12,(uint32_t)(r.sequence>>32));
 put32(out+16,r.failures);put32(out+28,crc(out,28));
}
bool p2_decode(const uint8_t *p,size_t n,p2_record *r){
 if(!p||!r||n!=P2_RECORD_BYTES||get32(p)!=UINT32_C(0x50324c47)||get32(p+4)!=1||
    get32(p+16)>6||get32(p+20)||get32(p+24)||get32(p+28)!=crc(p,28))return false;
 *r=(p2_record){(uint64_t)get32(p+8)|((uint64_t)get32(p+12)<<32),get32(p+16)};return true;
}
bool p2_load(const uint8_t a[P2_RECORD_BYTES],const uint8_t b[P2_RECORD_BYTES],p2_record *r){
 p2_record x,y;bool vx=p2_decode(a,P2_RECORD_BYTES,&x),vy=p2_decode(b,P2_RECORD_BYTES,&y);
 if(!r||(!vx&&!vy))return false;
 if(vx&&vy){
  if(x.sequence==y.sequence){if(memcmp(a,b,P2_RECORD_BYTES))return false;}
  else if(x.sequence>y.sequence){if(x.sequence-y.sequence!=1)return false;}
  else if(y.sequence-x.sequence!=1)return false;
 }
 *r=(!vy||(vx&&x.sequence>=y.sequence))?x:y;return true;
}
static void fault(p2_retry *p){p->phase=P2_FAULT;}
static bool time_ok(p2_retry *p,uint64_t now){if(!p->initialized||now<p->last){fault(p);p->initialized=true;return false;}p->last=now;return true;}
void p2_retry_init(p2_retry *p,const p2_record *r,uint64_t now,uint32_t jitter){
 if(!p)return;
 if(p->initialized){fault(p);return;}
 p->initialized=true;p->last=now;fault(p);
 uint64_t delay=P2_COOLDOWN_MS+jitter%300001U;
 if(!r||r->failures>6||r->sequence==UINT64_MAX||now>UINT64_MAX-delay)return;
 p->record=*r;p->due=now+delay;p->phase=P2_COOLDOWN;
}
p2_action p2_retry_poll(p2_retry *p,uint64_t now){
 if(!p||!time_ok(p,now))return P2_NOTHING;
 if(p->phase==P2_PERSISTING&&now>=p->due)fault(p);
 if(p->phase!=P2_COOLDOWN||now<p->due)return P2_NOTHING;
 if(now>UINT64_MAX-P2_ACK_MS){fault(p);return P2_NOTHING;}
 p2_record next={p->record.sequence+1,p->record.failures<6?p->record.failures+1:6};
 p2_encode(next,p->pending);p->due=now+P2_ACK_MS;p->phase=P2_PERSISTING;return P2_STORE;
}
p2_action p2_retry_ack(p2_retry *p,bool ok,const uint8_t *data,size_t n,uint64_t now){
 if(!p||!time_ok(p,now)||p->phase!=P2_PERSISTING)return P2_NOTHING;
 if(now>=p->due||!ok||!data||n!=P2_RECORD_BYTES||memcmp(data,p->pending,n)){
  fault(p);return P2_NOTHING;
 }
 if(!p2_decode(data,n,&p->record)){fault(p);return P2_NOTHING;}
 p->phase=P2_ISSUED;return P2_PERMIT;
}
