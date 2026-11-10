#include "drain.h"
void d_error(p2_drain *d){if(d){d->initialized=true;d->state=D_BLOCKED;}}
void d_init(p2_drain *d){if(!d)return;if(d->initialized){d_error(d);return;}d->initialized=true;d->state=D_CLOSED;}
static bool check(p2_drain *d,uint64_t now){
 if(!d)return false;
 if(!d->initialized||now<d->last){d->initialized=true;d_error(d);return false;}
 d->last=now;if(d->state==D_DRAINING&&now>=d->due)d_error(d);
 return d->state!=D_BLOCKED;
}
void d_tick(p2_drain *d,uint64_t now){(void)check(d,now);}
bool d_open(p2_drain *d,bool proof,uint64_t now){
 if(!check(d,now)||!proof||d->active||(d->state!=D_CLOSED&&d->state!=D_DRAINED))return false;
 if(d->epoch==UINT64_MAX){d_error(d);return false;}
 ++d->epoch;d->state=D_OPEN;return true;
}
bool d_admit(p2_drain *d,d_ticket *t,uint64_t now){
 if(!check(d,now)||!t||d->state!=D_OPEN||d->active>=P2_SLOTS)return false;
 if(d->serial==UINT64_MAX){d_error(d);return false;}
 for(unsigned i=0;i<P2_SLOTS;++i)if(!d->slots[i].live){
  d->slots[i]=(d_slot){true,false,++d->serial};++d->active;
  *t=(d_ticket){d->epoch,d->serial,i};return true;
 }
 d_error(d);return false;
}
void d_revoke(p2_drain *d,uint64_t now){
 if(!check(d,now)||d->state==D_DRAINING||d->state==D_DRAINED)return;
 /* Revoke is owner-linearized here, before any cancellation intent. */
 d->state=D_DRAINING;
 if(now>UINT64_MAX-P2_DRAIN_MS){d_error(d);return;}
 d->due=now+P2_DRAIN_MS;if(!d->active)d->state=D_DRAINED;
}
bool d_cancel_next(p2_drain *d,d_ticket *t,uint64_t now){
 if(!check(d,now)||!t||d->state!=D_DRAINING)return false;
 for(unsigned i=0;i<P2_SLOTS;++i)if(d->slots[i].live&&!d->slots[i].cancel_sent){
  d->slots[i].cancel_sent=true;*t=(d_ticket){d->epoch,d->slots[i].serial,i};return true;
 }
 return false;
}
void d_complete(p2_drain *d,d_ticket t,bool success,uint64_t now){
 if(!check(d,now)||t.slot>=P2_SLOTS||t.epoch!=d->epoch)return;
 d_slot *s=&d->slots[t.slot];if(!s->live||s->serial!=t.serial)return;
 if(!success){d_error(d);return;}
 s->live=false;--d->active;if(d->state==D_DRAINING&&!d->active)d->state=D_DRAINED;
}
