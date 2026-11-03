#include <stdio.h>
#include "recovery_policy.h"
#include "p2/ledger.h"
#include "p2/drain.h"
#include "p3/freshness.h"
#include "p4/coordinator.h"
#include "p5/owner.h"
#include "p5/rtos_bridge.h"
#include "p6/lifecycle.h"
#include "p6/task_adapter.h"
/* Compile check only. No credentials, SDK network, storage or restart adapter. */
void app_main(void)
{
    fr01_policy policy = {0};
    (void)fr01_policy_init(&policy, (fr01_ledger){false,0}, 0, 0);
    (void)fr01_policy_step(&policy, FR01_TICK, 0);
    p2_retry retry = {0};
    p2_retry_init(&retry, NULL, 0, 0);
    (void)p2_retry_poll(&retry, 0);
    p2_drain drain = {0};
    d_init(&drain);
    d_tick(&drain, 0);
    p3_owner proof = {0};
    p3_init(&proof, 0);
    p3_hint(&proof, P3_HINT_GOT_IP, 0);
    (void)p3_probe_result(&proof, (p3_ticket){0,0}, false, false, 0);
    p4_coord owner = {0};
    p4_init(&owner, 0);
    (void)p4_begin(&owner, 0);
    (void)p4_admit(&owner, false, false, 0, NULL);
    /* Compile-only FreeRTOS queue exercise, no Wi-Fi/RTOS task.
     * This target remains unflashed and cannot validate network readiness. */
    static p5_rtos offline_bridge;
    (void)p5_rtos_init(&offline_bridge,0);
    (void)p5_rtos_post(&offline_bridge,P3_HINT_GOT_IP);
    (void)p5_rtos_pump(&offline_bridge,0);
    static p6_runtime p6_model;
    (void)p6_init(&p6_model,0);
    (void)p6_step(&p6_model,0);
    /* Volatile false retains the real FreeRTOS task code in this
     * compile-only image but never starts the task in app_main. */
    static volatile bool p6_start_guard=false;
    static p6_task_ctx p6_task_model;
    if (p6_start_guard) (void)p6_task_start(&p6_task_model);
    printf("P6 compile-only: owner=%u; no task/transport executor\\n",
           (unsigned)p6_model.initialized);
    printf("P5 compile-only owner: status=%u, no Wi-Fi/TLS executor\n",
           (unsigned)p5_status(&offline_bridge.owner));
    printf("P4 offline owner: freshness=%u drain=%u; no network adapter\n",
           (unsigned)owner.freshness.state, (unsigned)owner.drain.state);
    printf("P3 offline compile check: state=%u; no TLS/SDK adapter\\n",
           (unsigned)proof.state);
    printf("P2 compile check: retry=%u drain=%u; no persistence or reboot executor\n",
           (unsigned)retry.phase, (unsigned)drain.state);
    printf("FR01 policy compile target: state=%u gate=CLOSED; no hardware recovery adapter\n",
           (unsigned)policy.state);
}
