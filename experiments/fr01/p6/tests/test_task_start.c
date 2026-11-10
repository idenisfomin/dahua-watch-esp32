#include "../task_adapter.h"
#include "stub_task.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>

static void test_measurement_oracle(p6_task_ctx *a)
{
    assert(atomic_load(&a->metrics.wakes)==0);
    assert(atomic_load(&a->metrics.max_gap_ms)==0);
    assert(atomic_load(&a->metrics.min_stack_free_bytes)==UINT32_MAX);
    p6_task_metrics_note(a,0,3000,false);
    assert(atomic_load(&a->metrics.wakes)==1);
    assert(atomic_load(&a->metrics.max_gap_ms)==0);
    assert(atomic_load(&a->metrics.min_stack_free_bytes)==3000);
    p6_task_metrics_note(a,100,3200,false);
    assert(atomic_load(&a->metrics.max_gap_ms)==100);
    assert(atomic_load(&a->metrics.min_stack_free_bytes)==3000);
    p6_task_metrics_note(a,350,2500,false);
    assert(atomic_load(&a->metrics.max_gap_ms)==250);
    assert(atomic_load(&a->metrics.min_stack_free_bytes)==2500);
    p6_task_metrics_note(a,601,2900,true);
    assert(atomic_load(&a->metrics.max_gap_ms)==251);
    assert(atomic_load(&a->metrics.fault_observations)==1);
    p6_task_metrics_note(a,701,3100,true);
    assert(atomic_load(&a->metrics.wakes)==5);
    assert(atomic_load(&a->metrics.max_gap_ms)==251);
    assert(atomic_load(&a->metrics.min_stack_free_bytes)==2500);
    assert(atomic_load(&a->metrics.fault_observations)==2);
    puts("P6_METRICS_ORACLE_PASS 100/250/251 max, HWM min, sticky faults");
}

int main(void)
{
    static p6_task_ctx a;
    assert(p6_task_start(&a));
    assert(p6_stub_create_calls==1);
    assert(p6_stub_stack_bytes==P6_TASK_STACK_BYTES);
    assert(sizeof(a.stack)==P6_TASK_STACK_BYTES);
    assert(a.handle!=NULL);
    test_measurement_oracle(&a);
    assert(!p6_task_start(&a));
    assert(atomic_load(&a.poisoned));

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
