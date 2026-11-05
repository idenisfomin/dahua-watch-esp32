#ifndef DG_NP06_SDK_WORKER_H
#define DG_NP06_SDK_WORKER_H

#include "worker_contract.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Never deleted, never joined. Port's task stays allocated until reboot.
 * SDK source compiles in isolated target but does not run in app_main. */
#define NP06_SDK_STACK_BYTES 4096U

typedef struct {
    StaticTask_t control;
    StackType_t stack[NP06_SDK_STACK_BYTES / sizeof(StackType_t)];
    TaskHandle_t handle;
    np06_session *session;
    void (*synthetic_work)(void *context);
    void *context;
    bool created;
} np06_sdk_worker;

/* Before task scheduling: session already bound, static storage live. */
bool np06_sdk_worker_create(np06_sdk_worker *worker,
                            np06_session *session,
                            void (*synthetic_work)(void *),
                            void *context);
/* Only a simulation trigger: does not imply work has completed. */
bool np06_sdk_worker_notify(np06_sdk_worker *worker);
uint32_t np06_sdk_ticks_now(void);

/* Actual platform-specific independent witnesses are NOT implemented;
 * these stubs explicitly prevent claiming task exit/callback quiescence. */
np06_probe_result np06_sdk_task_no_refs(void *context, tp_ticket ticket);
np06_probe_result np06_sdk_callbacks_unregistered(void *context, tp_ticket ticket);
#endif
