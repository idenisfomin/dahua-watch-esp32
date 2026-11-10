#pragma once
#include <stdint.h>
typedef void *TaskHandle_t;
typedef uint32_t UBaseType_t;
void vTaskDelay(uint32_t ticks);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
