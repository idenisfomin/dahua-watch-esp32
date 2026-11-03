#include "freertos/task.h"
#include "../stub_task.h"
#include <assert.h>
#include <string.h>

bool p6_stub_reject_create=false;
unsigned p6_stub_create_calls;
unsigned p6_stub_stack_bytes;

TaskHandle_t xTaskCreateStatic(TaskFunction_t fn,const char *name,
                uint32_t bytes,void *args,unsigned priority,
                StackType_t *stack,StaticTask_t *tcb)
{
    assert(fn && name && args && stack && tcb);
    assert(strcmp(name,"p6-owner")==0);
    assert(priority==2);
    ++p6_stub_create_calls;
    p6_stub_stack_bytes=bytes;
    if(p6_stub_reject_create)return NULL;
    return (TaskHandle_t)tcb;
}
TickType_t xTaskGetTickCount(void) { return 0; }
BaseType_t xTaskDelayUntil(TickType_t *last,TickType_t step)
{
    if(last) *last+=step;
    return pdPASS;
}
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t handle)
{
    (void)handle;
    return 3000; /* Host stub, NOT a real FreeRTOS stack reading. */
}
int64_t esp_timer_get_time(void) { return 0; }
