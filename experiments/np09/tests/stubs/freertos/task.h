#ifndef DG_NP09_TEST_TASK
#define DG_NP09_TEST_TASK
#include "freertos/FreeRTOS.h"
typedef void *TaskHandle_t;
TaskHandle_t xTaskGetCurrentTaskHandle(void);
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t task);
#endif
