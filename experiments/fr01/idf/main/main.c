#include <stdio.h>
#include "recovery_policy.h"
/* Compile check only. No credentials, SDK network, storage or restart adapter. */
void app_main(void)
{
    fr01_policy policy = {0};
    (void)fr01_policy_init(&policy, (fr01_ledger){false,0}, 0, 0);
    (void)fr01_policy_step(&policy, FR01_TICK, 0);
    printf("FR01 policy compile target: state=%u gate=CLOSED; no hardware recovery adapter\n",
           (unsigned)policy.state);
}
