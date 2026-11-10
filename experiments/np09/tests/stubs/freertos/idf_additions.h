#ifndef NP09_H04_MOCK_ADDITIONS_H
#define NP09_H04_MOCK_ADDITIONS_H
#include "freertos/task.h"
TaskHandle_t xTaskCreateStaticPinnedToCore(TaskFunction_t fn, const char *name,
    uint32_t depth, void *arg, UBaseType_t priority, StackType_t *stack,
    StaticTask_t *tcb, const BaseType_t core);
#endif
