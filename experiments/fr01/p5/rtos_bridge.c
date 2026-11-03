#include "rtos_bridge.h"
#include <stddef.h>

static void poisoned(p5_rtos *r,uint64_t now)
{
    if(r && r->owner.initialized)
        p5_hint(&r->owner,P3_HINT_QUEUE_FAULT,now);
}
bool p5_rtos_init(p5_rtos *r,uint64_t now)
{
    if(!r) return false;
    if(r->initialized) {
        /* Do not destroy or recreate a queue with live producers. */
        atomic_store(&r->overflowed,true);
        poisoned(r,now);
        return false;
    }
    r->initialized=true;
    atomic_init(&r->overflowed,false);
    p5_init(&r->owner,now);
    r->queue=xQueueCreateStatic(P5_EVENTS_CAP,sizeof(p3_hint_kind),
                                r->queue_storage,&r->queue_buffer);
    if(!r->queue) {
        atomic_store(&r->overflowed,true);
        poisoned(r,now);
        return false;
    }
    return true;
}
bool p5_rtos_post(p5_rtos *r,p3_hint_kind ev)
{
    if(!r||!r->initialized||!r->queue) return false;
    if(atomic_load(&r->overflowed)) return false;
    switch(ev) {
    case P3_HINT_CONNECTED:
    case P3_HINT_GOT_IP:
    case P3_HINT_DISCONNECTED:
    case P3_HINT_LOST_IP:
    case P3_HINT_STOPPED:
    case P3_HINT_QUEUE_FAULT:
        break;
    default:
        atomic_store(&r->overflowed,true);
        return false;
    }
    if(xQueueSend(r->queue,&ev,0)!=pdPASS) {
        atomic_store(&r->overflowed,true);
        return false;
    }
    return true;
}
p5_action p5_rtos_pump(p5_rtos *r,uint64_t now)
{
    p5_action fault={P5_FAULT_INTENT,{0}};
    if(!r||!r->initialized||!r->queue) return fault;
    if(atomic_load(&r->overflowed)) {
        poisoned(r,now);
        return p5_poll(&r->owner,now);
    }
    for(unsigned i=0;i<P5_EVENTS_CAP;++i) {
        p3_hint_kind ev;
        if(xQueueReceive(r->queue,&ev,0)!=pdPASS) break;
        if(atomic_load(&r->overflowed)) {
            poisoned(r,now);
            break;
        }
        p5_hint(&r->owner,ev,now);
        if(atomic_load(&r->overflowed)) {
            poisoned(r,now);
            break;
        }
    }
    if(atomic_load(&r->overflowed)) poisoned(r,now);
    return p5_poll(&r->owner,now);
}
