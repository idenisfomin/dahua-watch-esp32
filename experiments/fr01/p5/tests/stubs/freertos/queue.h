#ifndef P5_TEST_FREERTOS_QUEUE_H
#define P5_TEST_FREERTOS_QUEUE_H
#include "FreeRTOS.h"
#include <pthread.h>
#include <stdbool.h>
typedef struct p5_fake_queue {
    pthread_mutex_t mutex;
    uint8_t *bytes;
    size_t capacity,item_size;
    size_t head,tail,count;
    bool force_fail;
} StaticQueue_t;
typedef StaticQueue_t *QueueHandle_t;
QueueHandle_t xQueueCreateStatic(UBaseType_t count,UBaseType_t size,
                                uint8_t *storage,StaticQueue_t *q);
BaseType_t xQueueGenericSend(QueueHandle_t q,const void *item,TickType_t ticks,BaseType_t pos);
#define xQueueSend(q,item,ticks) xQueueGenericSend((q),(item),(ticks),0)
BaseType_t xQueueReceive(QueueHandle_t q,void *item,TickType_t ticks);
#endif
