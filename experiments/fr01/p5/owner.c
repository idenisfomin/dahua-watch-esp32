#include "owner.h"
#include <limits.h>
#include <stddef.h>

static void fault(p5_owner *o,uint64_t now)
{
    if (!o) return;
    o->fatal=true;
    o->awaiting_ack=false;
    o->retry_scheduled=false;
    p4_hint(&o->model,P3_HINT_QUEUE_FAULT,now);
}
static bool advance(p5_owner *o,uint64_t now)
{
    if (!o || !o->initialized) return false;
    if (now<o->last_ms) { fault(o,o->last_ms); return false; }
    o->last_ms=now;
    p4_tick(&o->model,now);
    if (o->model.freshness.state==P3_QUARANTINED ||
        o->model.drain.state==D_BLOCKED) {
        fault(o,now);
        return false;
    }
    if (o->fatal) return false;
    if (o->awaiting_ack && now>=o->ack_due) {
        fault(o,now);
        return false;
    }
    return true;
}
static uint64_t delay_ms(uint32_t attempts)
{
    uint64_t delay=UINT64_C(1000);
    /* attempts already counts issued CONNECT intents, so second
     * attempt waits 2000 ms, third 4000 ms, capped at 60 seconds. */
    for (uint32_t i=0;i<attempts && delay<P5_MAX_RETRY_MS;++i) {
        delay*=2;
        if(delay>P5_MAX_RETRY_MS) delay=P5_MAX_RETRY_MS;
    }
    return delay;
}
static bool schedule(p5_owner *o,uint64_t now)
{
    uint64_t d=delay_ms(o->attempts);
    if (now>UINT64_MAX-d) { fault(o,now); return false; }
    o->retry_due=now+d;
    o->retry_scheduled=true;
    return true;
}
void p5_init(p5_owner *o,uint64_t now)
{
    if (!o) return;
    if(o->initialized) { fault(o,now>=o->last_ms?now:o->last_ms); return; }
    o->initialized=true;
    o->last_ms=now;
    p4_init(&o->model,now);
}
bool p5_request(p5_owner *o,uint64_t now)
{
    if(!advance(o,now)) return false;
    o->wanted=true;
    if(!o->retry_scheduled && !o->awaiting_ack &&
        o->model.freshness.state==P3_OFFLINE &&
        o->model.drain.active==0 &&
        (o->model.drain.state==D_CLOSED ||
         o->model.drain.state==D_DRAINED))
        return schedule(o,now);
    return true;
}
void p5_hint(p5_owner *o,p3_hint_kind hint,uint64_t now)
{
    if(!advance(o,now)) return;
    p4_hint(&o->model,hint,now);
    if(o->model.freshness.state==P3_QUARANTINED) {
        fault(o,now);return;
    }
    if ((hint==P3_HINT_DISCONNECTED||hint==P3_HINT_LOST_IP) &&
        o->wanted && !o->awaiting_ack)
        (void)schedule(o,now);
}
p5_action p5_poll(p5_owner *o,uint64_t now)
{
    p5_action a={P5_NONE,{0}};
    if(!o||!o->initialized) { a.kind=P5_FAULT_INTENT; return a; }
    bool valid=advance(o,now);
    /* During P3 fatal, cancellation still allowed if P2 is DRAINING:
     * cancel intents do not free slots or enable new network work. */
    if(o->model.drain.state==D_DRAINING) {
        d_ticket t;
        if(p4_cancel_next(&o->model,now,&t)) {
            a.kind=P5_CANCEL_INTENT;
            a.ticket=t;
            return a;
        }
    }
    if(!valid||o->fatal) { a.kind=P5_FAULT_INTENT; return a; }
    if (!o->wanted || o->awaiting_ack) return a;
    if (!o->retry_scheduled && o->model.freshness.state==P3_OFFLINE &&
        o->model.drain.active==0 &&
        (o->model.drain.state==D_CLOSED ||
         o->model.drain.state==D_DRAINED)) {
        if(!schedule(o,now)) {a.kind=P5_FAULT_INTENT;return a;}
    }
    if(!o->retry_scheduled||now<o->retry_due) return a;
    if(o->model.freshness.state!=P3_OFFLINE ||
       o->model.drain.active!=0 ||
       (o->model.drain.state!=D_CLOSED &&
        o->model.drain.state!=D_DRAINED)) return a;
    if(o->attempts==UINT32_MAX || now>UINT64_MAX-P5_ACK_TIMEOUT_MS) {
        fault(o,now);a.kind=P5_FAULT_INTENT;return a;
    }
    if(!p4_begin(&o->model,now)) {
        fault(o,now);a.kind=P5_FAULT_INTENT;return a;
    }
    ++o->attempts;
    o->retry_scheduled=false;
    o->awaiting_ack=true;
    o->ack_due=now+P5_ACK_TIMEOUT_MS;
    a.kind=P5_CONNECT_INTENT;
    return a;
}
void p5_connect_ack(p5_owner *o,bool accepted,uint64_t now)
{
    if(!advance(o,now)) return;
    if(!o->awaiting_ack) {fault(o,now);return;}
    o->awaiting_ack=false;
    if(!accepted) {
        p4_hint(&o->model,P3_HINT_DISCONNECTED,now);
        (void)schedule(o,now);
    }
}
bool p5_probe_start(p5_owner *o,bool ap,bool ip,uint64_t now,p3_ticket *out)
{
    if(!advance(o,now)||o->awaiting_ack) return false;
    return p4_probe_start(&o->model,ap,ip,now,out);
}
bool p5_probe_result(p5_owner *o,p3_ticket ticket,bool auth,bool challenge,uint64_t now)
{
    if(!advance(o,now)||o->awaiting_ack) return false;
    bool ok=p4_probe_result(&o->model,ticket,auth,challenge,now);
    if(ok) {
        o->attempts=0; o->retry_scheduled=false;
    } else if(o->model.freshness.state==P3_OFFLINE && o->wanted) {
        (void)schedule(o,now);
    }
    return ok;
}
bool p5_admit(p5_owner *o,bool ap,bool ip,uint64_t now,d_ticket *out)
{
    if(!advance(o,now)||o->awaiting_ack) return false;
    bool ok=p4_admit(&o->model,ap,ip,now,out);
    if(!ok && o->wanted && o->model.freshness.state==P3_OFFLINE &&
       !o->retry_scheduled) (void)schedule(o,now);
    return ok;
}
void p5_complete(p5_owner *o,d_ticket ticket,bool success,uint64_t now)
{
    if(!o||!o->initialized) return;
    (void)advance(o,now);
    p4_complete(&o->model,ticket,success,now);
    (void)advance(o,now);
}
p5_state p5_status(const p5_owner *o)
{
    if(!o||!o->initialized||o->fatal||
       o->model.freshness.state==P3_QUARANTINED ||
       o->model.drain.state==D_BLOCKED) return P5_FAULT;
    if(o->model.drain.state==D_DRAINING) return P5_DRAIN;
    if(o->model.drain.state==D_OPEN &&
       o->model.freshness.state==P3_PROVEN) return P5_ACTIVE;
    if(o->awaiting_ack) return P5_CONNECT_OUTSTANDING;
    if(o->model.freshness.state==P3_CONNECTING ||
       o->model.freshness.state==P3_PROBING) return P5_CONNECTING;
    return o->wanted ? P5_WAIT_RETRY:P5_IDLE;
}
