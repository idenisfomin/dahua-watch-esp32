#include <stdio.h>
#include "recovery_policy.h"
#include "p2/ledger.h"
#include "p2/drain.h"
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
    printf("P2 compile check: retry=%u drain=%u; no persistence or reboot executor\n",
           (unsigned)retry.phase, (unsigned)drain.state);
    printf("FR01 policy compile target: state=%u gate=CLOSED; no hardware recovery adapter\n",
           (unsigned)policy.state);
}
