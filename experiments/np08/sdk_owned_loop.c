#include "sdk_owned_loop.h"
#include <stddef.h>

static bool usable(const np08_sdk_loop *s) {
    return s!=NULL && s->owner!=NULL && s->owner->initialized &&
           s->session!=NULL && s->session->initialized;
}
/* Handler context stays allocated until SDK unregister AND loop delete.
 * No operation-owned state may be read without successful NP06 gate. */
static void np08_handler(void *context,esp_event_base_t base,
                         int32_t id,void *payload) {
    (void)payload;
    np08_sdk_loop *s=(np08_sdk_loop *)context;
    if(!usable(s) || base!=s->base || id!=s->event_id) {
        if(usable(s)) (void)np08_signal_fault(s->owner,s->ticket);
        return;
    }
    if(np06_callback_enter(s->session,s->ticket)!=NP06_OK) return;
    s->callback(s->callback_context,id);
    (void)np06_callback_leave(s->session,s->ticket);
}

np08_status np08_sdk_open(np08_sdk_loop *s,np08_owner *owner,
                           esp_event_base_t base,int32_t id,
                           np08_synthetic_cb cb,void *context) {
    if(s==NULL || owner==NULL || !owner->initialized ||
       owner->session==NULL || base==NULL || cb==NULL ||
       s->created || s->registered || s->handle!=NULL ||
       s->instance!=NULL || s->owner!=NULL ||
       np08_get_phase(owner)!=NP08_READY) return NP08_INVALID;

    /* The SDK internally allocates queue and mutex. No task is created. */
    const esp_event_loop_args_t args={
        .queue_size=NP08_SDK_QUEUE_SIZE,
        .task_name=NULL,
        .task_priority=0,
        .task_stack_size=0,
        .task_core_id=0
    };
    esp_event_loop_handle_t loop=NULL;
    if(esp_event_loop_create(&args,&loop)!=ESP_OK || loop==NULL) {
        (void)np08_owner_registered(owner,owner->ticket,false);
        return NP08_QUARANTINED;
    }
    s->owner=owner; s->session=owner->session; s->ticket=owner->ticket;
    s->base=base; s->event_id=id; s->callback=cb;
    s->callback_context=context; s->handle=loop; s->created=true;

    esp_event_handler_instance_t instance=NULL;
    if(esp_event_handler_instance_register_with(loop,base,id,
           np08_handler,s,&instance)!=ESP_OK || instance==NULL) {
        /* No handler was successfully registered; cleanup of this
         * isolated unexposed loop is safe in the owner setup path.
         * If deletion itself fails we retain s->handle, quarantined. */
        (void)np08_owner_registered(owner,owner->ticket,false);
        if(esp_event_loop_delete(loop)==ESP_OK) {
            s->handle=NULL; s->created=false;
        }
        return NP08_QUARANTINED;
    }
    s->instance=instance; s->registered=true;
    return np08_owner_registered(owner,owner->ticket,true);
}

np08_status np08_sdk_post_bounded(np08_sdk_loop *s,tp_ticket ticket,
                                  TickType_t wait_ticks) {
    if(wait_ticks>(TickType_t)NP08_SDK_POST_MAX_WAIT_TICKS)
        return NP08_INVALID;
    if(s==NULL || s->owner==NULL) return NP08_INVALID;
    /* Acquire lease BEFORE reading handle/registered: after STOP, the
     * owner may free them, and reading outside a lease is a C data race. */
    np08_lease lease={0};
    const np08_status acquired=np08_begin_post(s->owner,ticket,&lease);
    if(acquired!=NP08_OK) {
        if(lease.held) (void)np08_end_post(s->owner,&lease,true);
        return acquired;
    }
    if(!s->created || !s->registered || s->handle==NULL) {
        (void)np08_end_post(s->owner,&lease,false);
        return NP08_QUARANTINED;
    }
    const esp_err_t rc=esp_event_post_to(s->handle,s->base,s->event_id,
                                         NULL,0,wait_ticks);
    return np08_end_post(s->owner,&lease,rc==ESP_OK);
}
np08_status np08_sdk_post(np08_sdk_loop *s,tp_ticket ticket) {
    return np08_sdk_post_bounded(s,ticket,(TickType_t)0);
}

np08_status np08_sdk_dispatch(np08_sdk_loop *s) {
    if(!usable(s) || !s->registered || s->handle==NULL) return NP08_INVALID;
    np08_status result=np08_owner_dispatch_begin(s->owner,s->ticket);
    if(result!=NP08_OK) return result;
    const esp_err_t rc=esp_event_loop_run(s->handle,(TickType_t)0);
    return np08_owner_dispatch_end(s->owner,s->ticket,rc==ESP_OK);
}

np08_status np08_sdk_stop(np08_sdk_loop *s) {
    if(!usable(s) || !s->registered) return NP08_INVALID;
    return np08_owner_stop(s->owner,s->ticket);
}

np08_status np08_sdk_teardown(np08_sdk_loop *s) {
    if(!usable(s) || !s->created || !s->registered ||
       s->handle==NULL || s->instance==NULL) return NP08_INVALID;
    const np08_status permission=np08_owner_can_unregister(s->owner,s->ticket);
    if(permission!=NP08_OK) return permission;
    const esp_err_t rc=esp_event_handler_instance_unregister_with(
        s->handle,s->base,s->event_id,s->instance);
    const np08_status stage=np08_owner_unregistered(s->owner,
                                                    s->ticket,rc==ESP_OK);
    if(stage!=NP08_OK) return stage;
    /* No producer lease, no dispatcher, no NP06 callback in progress;
     * event loop uses no own task. Other API callers are forbidden. */
    const esp_err_t deleted=esp_event_loop_delete(s->handle);
    const np08_status outcome=np08_owner_retire(s->owner,s->ticket,
                                                deleted==ESP_OK);
    if(outcome==NP08_RETIRED) {
        s->handle=NULL; s->instance=NULL;
        s->registered=false; s->created=false;
    }
    return outcome;
}
np06_probe_result np08_sdk_runtime_witness(void *context,tp_ticket ticket) {
    (void)context; (void)ticket;
    return NP06_PROBE_PENDING; /* Host code does not establish HIL. */
}
