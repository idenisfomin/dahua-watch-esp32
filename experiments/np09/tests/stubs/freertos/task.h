#ifndef DG_NP09_TEST_TASK
#define DG_NP09_TEST_TASK
#include "freertos/FreeRTOS.h"
typedef void *TaskHandle_t;
TaskHandle_t xTaskGetCurrentTaskHandle(void);
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t task);
#ifdef NP09_H03_HOST
#include <stdint.h>
typedef uint32_t UBaseType_t;
typedef uint32_t StackType_t;
typedef void (*TaskFunction_t)(void *);
typedef struct { uintptr_t reserved[8]; } StaticTask_t;
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define tskIDLE_PRIORITY 0U
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
TaskHandle_t xTaskCreateStatic(TaskFunction_t fn, const char *name,
    uint32_t depth, void *arg, UBaseType_t priority,
    StackType_t *stack, StaticTask_t *tcb);
void xTaskNotifyGive(TaskHandle_t handle);
uint32_t ulTaskNotifyTake(int clear, TickType_t ticks);
#endif
#ifdef NP09_H04_HOST
#include <stdint.h>
typedef int BaseType_t;
typedef uint32_t UBaseType_t;
typedef uint32_t StackType_t;
typedef void (*TaskFunction_t)(void *);
typedef struct {uintptr_t reserved[16];} StaticTask_t;
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define tskIDLE_PRIORITY 0U
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
TickType_t xTaskGetTickCount(void);
void vTaskDelay(TickType_t ticks);
void xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(int clear, TickType_t ticks);
#endif
#endif
