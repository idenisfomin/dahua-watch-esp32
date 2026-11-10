#include "sdk_worker.h"
#include <stddef.h>

_Static_assert(NP06_SDK_STACK_BYTES % sizeof(StackType_t) == 0U,
               "static stack allocation must cover requested byte depth");
_Static_assert(sizeof(TickType_t) == sizeof(uint32_t),
               "NP06 tick wrapper requires 32-bit FreeRTOS ticks");

static void np06_task_entry(void *opaque) {
    np06_sdk_worker *w=(np06_sdk_worker *)opaque;
    for (;;) {
        if (ulTaskNotifyTake(pdTRUE,portMAX_DELAY)==0U) continue;
        if (w==NULL || w->session==NULL || w->synthetic_work==NULL)
            continue;
        const tp_ticket ticket=w->session->ticket;
        if (np06_worker_begin(w->session,ticket)!=NP06_OK)
            continue;
        /* Synthetic, no SDK HTTP or real Dahua/Telegram calls here.
         * The worker MUST relinquish operation-owned data before PARKED.
         * The persistent FreeRTOS task itself remains allocated. */
        w->synthetic_work(w->context);
        (void)np06_worker_park(w->session,ticket);
        /* This line does NOT mean vTaskDelete or actual task join. */
    }
}

bool np06_sdk_worker_create(np06_sdk_worker *w,
                            np06_session *session,
                            void (*synthetic_work)(void *),
                            void *context) {
    if (w==NULL || session==NULL || synthetic_work==NULL ||
        w->created || w->handle!=NULL || w->session!=NULL ||
        np06_get_phase(session)!=NP06_BOUND ||
        (atomic_load_explicit(&session->callback_word,
                              memory_order_seq_cst)&NP06_STOP_MASK)!=0U)
        return false;
#if (configSUPPORT_STATIC_ALLOCATION == 1)
    w->session=session;
    w->synthetic_work=synthetic_work;
    w->context=context;
    TaskHandle_t h=xTaskCreateStatic(np06_task_entry,"np06_lab",
                    NP06_SDK_STACK_BYTES,w,
                    tskIDLE_PRIORITY+1U,w->stack,&w->control);
    if (h==NULL) {
        w->session=NULL;
        w->synthetic_work=NULL;
        w->context=NULL;
        return false;
    }
    w->handle=h;
    w->created=true;
    return true;
#else
    (void)context;
    return false;
#endif
}

bool np06_sdk_worker_notify(np06_sdk_worker *w) {
    if (w==NULL || !w->created || w->handle==NULL || w->session==NULL ||
        np06_get_phase(w->session)!=NP06_BOUND ||
        (atomic_load_explicit(&w->session->callback_word,
                              memory_order_seq_cst)&NP06_STOP_MASK)!=0U)
        return false;
    return xTaskNotifyGive(w->handle)==pdPASS;
}

uint32_t np06_sdk_ticks_now(void) {
    return (uint32_t)xTaskGetTickCount();
}

np06_probe_result np06_sdk_task_no_refs(void *context, tp_ticket ticket) {
    (void)context; (void)ticket;
    return NP06_PROBE_PENDING; /* No real worker task join witness. */
}
np06_probe_result np06_sdk_callbacks_unregistered(void *context,
                                                   tp_ticket ticket) {
    (void)context; (void)ticket;
    return NP06_PROBE_PENDING; /* No SDK callback unregistration witness. */
}
