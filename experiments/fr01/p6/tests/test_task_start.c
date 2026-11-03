#include "../task_adapter.h"
#include "stub_task.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    static p6_task_ctx a;
    assert(p6_task_start(&a));
    assert(p6_stub_create_calls==1);
    assert(p6_stub_stack_bytes==P6_TASK_STACK_BYTES);
    assert(sizeof(a.stack)==P6_TASK_STACK_BYTES);
    assert(a.handle!=NULL);
    assert(!p6_task_start(&a));
    assert(atomic_load(&a.poisoned));
    /* Test never invokes the created task. No scheduling guarantee. */

    static p6_task_ctx b;
    p6_stub_reject_create=true;
    assert(!p6_task_start(&b));
    assert(p6_stub_create_calls==2);
    assert(atomic_load(&b.poisoned));
    assert(b.owner.bridge.owner.model.freshness.state==P3_QUARANTINED);
    assert(!p6_task_start(&b));

    puts("P6_TASK_CREATE_HOST_PASS success/duplicate/failure; no scheduler run");
    return 0;
}
