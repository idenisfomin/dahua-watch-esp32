#ifndef NP05_HOST_QUEUE_H
#define NP05_HOST_QUEUE_H
#include "freertos/FreeRTOS.h"
typedef struct { unsigned state; } StaticQueue_t;
typedef struct host_fake_queue *QueueHandle_t;
QueueHandle_t xQueueCreateStatic(UBaseType_t count, UBaseType_t item_size,
                                  unsigned char *storage, StaticQueue_t *q);
BaseType_t xQueueSendToBack(QueueHandle_t q, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait);
#endif
