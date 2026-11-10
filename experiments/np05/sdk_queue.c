#include "sdk_queue.h"

#include <stddef.h>

bool np05_sdk_queue_init(np05_sdk_queue *q) {
    if (q == NULL || q->initialized || q->handle != NULL)
        return false;
#if (configSUPPORT_STATIC_ALLOCATION == 1)
    QueueHandle_t handle=xQueueCreateStatic(
        (UBaseType_t)NP05_CAPACITY,
        (UBaseType_t)sizeof(np04_event),
        q->storage, &q->control);
    if (handle == NULL) return false;
    q->handle=handle;
    q->initialized=true;
    return true;
#else
    return false;
#endif
}
static np05_send_result send_zero(void *context, const np04_event *ev) {
    np05_sdk_queue *q=(np05_sdk_queue *)context;
    if (q == NULL || !q->initialized || q->handle == NULL || ev == NULL)
        return NP05_SEND_FAULT;
    const BaseType_t rc=xQueueSendToBack(q->handle,ev,(TickType_t)0);
    return rc == pdPASS ? NP05_SEND_OK :
           rc == errQUEUE_FULL ? NP05_SEND_FULL : NP05_SEND_FAULT;
}
static np05_recv_result recv_zero(void *context, np04_event *out) {
    np05_sdk_queue *q=(np05_sdk_queue *)context;
    if (q == NULL || !q->initialized || q->handle == NULL || out == NULL)
        return NP05_RECV_FAULT;
    const BaseType_t rc=xQueueReceive(q->handle,out,(TickType_t)0);
    return rc == pdTRUE ? NP05_RECV_OK :
           rc == pdFALSE ? NP05_RECV_EMPTY : NP05_RECV_FAULT;
}
np05_queue_backend np05_sdk_queue_backend(np05_sdk_queue *q) {
    const np05_queue_backend b = {send_zero,recv_zero,q};
    return b;
}
