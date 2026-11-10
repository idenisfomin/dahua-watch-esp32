#ifndef P6_TEST_FREERTOS_TASK_H
#define P6_TEST_FREERTOS_TASK_H
#include "freertos/FreeRTOS.h"
#include <stdint.h>
typedef uint32_t StackType_t;
typedef unsigned UBaseType_t;
typedef struct {int placeholder;} StaticTask_t;
typedef void * TaskHandle_t;
typedef void (*TaskFunction_t)(void *);
TaskHandle_t xTaskCreateStatic(TaskFunction_t fn,const char *name,
              uint32_t stack_depth, void *args,unsigned priority,
              StackType_t *stack,StaticTask_t *tcb);
TickType_t xTaskGetTickCount(void);
BaseType_t xTaskDelayUntil(TickType_t *last,TickType_t interval);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
#define pdMS_TO_TICKS(ms) ((TickType_t)((ms)/10U))
#endif
