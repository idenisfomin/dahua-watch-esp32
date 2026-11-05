#include "sdk_event_release.h"
#include <stddef.h>

np07_status np07_sdk_unregister(np07_release *r,tp_ticket t,
                                esp_event_base_t base,int32_t event_id,
                                esp_event_handler_instance_t instance) {
    if (r==NULL || !r->armed || r->session==NULL) return NP07_INVALID;
    if (r->ticket.epoch!=t.epoch || r->ticket.serial!=t.serial ||
        r->ticket.owner_id!=t.owner_id) return NP07_STALE;
    if (base==NULL || instance==NULL) return NP07_INVALID;
    const unsigned bits=np07_evidence(r);
    if ((bits&NP07_FATAL)!=0U) return NP07_QUARANTINED;
    if ((bits&NP07_UNREGISTERED)!=0U) return NP07_BLOCKED;
    if ((bits&NP07_HTTP_REQUIRED)!=NP07_HTTP_REQUIRED ||
        np06_get_phase(r->session)!=NP06_PARKED ||
        (atomic_load_explicit(&r->session->callback_word,
                              memory_order_seq_cst)&NP06_STOP_MASK)==0U)
        return NP07_WAIT;

    const esp_err_t result=esp_event_handler_instance_unregister(
        base,event_id,instance);
    const np07_status recorded=np07_note_unregistered(r,t,result==ESP_OK);
    /* Unregister success does not establish an event-loop drain barrier. */
    return recorded==NP07_OK ? NP07_WAIT : recorded;
}
np06_probe_result np07_sdk_callback_barrier(void *context,tp_ticket ticket) {
    (void)context; (void)ticket;
    return NP06_PROBE_PENDING;
}
