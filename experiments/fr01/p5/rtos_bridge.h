#ifndef FR01_P5_RTOS_BRIDGE_H
#define FR01_P5_RTOS_BRIDGE_H
/* Experimental FreeRTOS task-context bridge. NO Wi-Fi or network I/O. */
#include "owner.h"
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define P5_EVENTS_CAP 16U
typedef struct {
    p5_owner owner;
    StaticQueue_t queue_buffer;
    uint8_t queue_storage[P5_EVENTS_CAP * sizeof(p3_hint_kind)];
    QueueHandle_t queue;
    atomic_bool overflowed;
    bool initialized;
} p5_rtos;

/* Caller must zero-initialize once, retain for entire callback lifetime.
 * Does not create a task or register driver callbacks. */
bool p5_rtos_init(p5_rtos *r,uint64_t now);
/* Task-context only, NOT ISR-safe. Bounded, nonblocking callback forwarding. */
bool p5_rtos_post(p5_rtos *r,p3_hint_kind event);
/* Called by ONE owner task at bounded intervals. No blocking. */
p5_action p5_rtos_pump(p5_rtos *r,uint64_t now);
#endif
