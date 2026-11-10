#include "freertos/queue.h"
#include <assert.h>
#include <string.h>
QueueHandle_t xQueueCreateStatic(UBaseType_t count,UBaseType_t size,
                                uint8_t *storage,StaticQueue_t *q)
{
    if(!q||!storage||!count||!size)return NULL;
    assert(pthread_mutex_init(&q->mutex,NULL)==0);
    q->capacity=count;q->item_size=size;q->bytes=storage;
    q->head=q->tail=q->count=0;
    q->force_fail=false;
    return q;
}
BaseType_t xQueueGenericSend(QueueHandle_t q,const void *item,TickType_t ticks,BaseType_t pos)
{
    assert(ticks==0&&pos==0);
    if(!q||!item)return pdFAIL;
    assert(pthread_mutex_lock(&q->mutex)==0);
    BaseType_t ok=pdFAIL;
    if(!q->force_fail && q->count<q->capacity) {
        memcpy(q->bytes+q->tail*q->item_size,item,q->item_size);
        q->tail=(q->tail+1)%q->capacity;
        ++q->count;
        ok=pdPASS;
    }
    assert(pthread_mutex_unlock(&q->mutex)==0);
    return ok;
}
BaseType_t xQueueReceive(QueueHandle_t q,void *item,TickType_t ticks)
{
    assert(ticks==0);
    if(!q||!item)return pdFAIL;
    assert(pthread_mutex_lock(&q->mutex)==0);
    BaseType_t ok=pdFAIL;
    if(q->count) {
        memcpy(item,q->bytes+q->head*q->item_size,q->item_size);
        q->head=(q->head+1)%q->capacity;
        --q->count;
        ok=pdPASS;
    }
    assert(pthread_mutex_unlock(&q->mutex)==0);
    return ok;
}
