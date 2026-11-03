/* Reference for test only: fake creation, no scheduler execution. */
#ifndef P6_STUB_TASK_H
#define P6_STUB_TASK_H
#include <stdbool.h>
extern bool p6_stub_reject_create;
extern unsigned p6_stub_create_calls;
extern unsigned p6_stub_stack_bytes;
#endif
