#ifndef DAHUA_NP05_SDK_QUEUE_H
#define DAHUA_NP05_SDK_QUEUE_H

#include "mpsc_owner.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/* Static lifetime; no delete while any producer or consumer exists.
 * Task context only, NOT FromISR. This port does not start tasks. */
typedef struct {
    StaticQueue_t control;
    uint8_t storage[NP05_CAPACITY * sizeof(np04_event)];
    QueueHandle_t handle;
    bool initialized;
} np05_sdk_queue;

bool np05_sdk_queue_init(np05_sdk_queue *q);
np05_queue_backend np05_sdk_queue_backend(np05_sdk_queue *q);

#endif
