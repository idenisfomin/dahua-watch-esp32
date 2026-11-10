#ifndef NP06_FREERTOS_TASK_STUB_H
#define NP06_FREERTOS_TASK_STUB_H
#include "freertos/FreeRTOS.h"
typedef void (*TaskFunction_t)(void *);
typedef struct { unsigned marker; } StaticTask_t;
typedef void *TaskHandle_t;
TaskHandle_t xTaskCreateStatic(TaskFunction_t fn, const char *name,
    uint32_t depth, void *parameter, UBaseType_t priority,
    StackType_t *stack, StaticTask_t *tcb);
BaseType_t xTaskNotifyGive(TaskHandle_t h);
uint32_t ulTaskNotifyTake(BaseType_t clear,TickType_t ticks);
TickType_t xTaskGetTickCount(void);
#endif
