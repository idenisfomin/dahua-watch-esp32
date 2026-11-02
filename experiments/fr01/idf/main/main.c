#include <stdio.h>
#include "recovery_policy.h"
#include "p2/ledger.h"
#include "p2/drain.h"
#include "p3/freshness.h"
#include "p4/coordinator.h"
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
    printf("P4 offline owner: freshness=%u drain=%u; no network adapter\n",
           (unsigned)owner.freshness.state, (unsigned)owner.drain.state);
    printf("P3 offline compile check: state=%u; no TLS/SDK adapter\\n",
           (unsigned)proof.state);
    printf("P2 compile check: retry=%u drain=%u; no persistence or reboot executor\n",
           (unsigned)retry.phase, (unsigned)drain.state);
    printf("FR01 policy compile target: state=%u gate=CLOSED; no hardware recovery adapter\n",
           (unsigned)policy.state);
}
