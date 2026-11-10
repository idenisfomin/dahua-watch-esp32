#ifndef NP06_FREERTOS_STUB_H
#define NP06_FREERTOS_STUB_H
#include <stdint.h>
typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
typedef uint32_t StackType_t;
#define pdTRUE 1
#define pdPASS 1
#define configSUPPORT_STATIC_ALLOCATION 1
#define portMAX_DELAY UINT32_MAX
#define tskIDLE_PRIORITY ((UBaseType_t)0U)
#endif
