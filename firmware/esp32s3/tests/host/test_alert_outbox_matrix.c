/* Independently enumerated response/revocation patterns for 8 attempts. */
#include "s3_alert_outbox.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static s3_account_monitor_t monitor;
static s3_alert_outbox_t outbox;
static const uint64_t expected_delays[7] = {
    1000U,2000U,4000U,8000U,16000U,32000U,60000U
};

static void fixture(void)
{
    users_snapshot_t base={0},other={0};
    base.validated_complete=1;
    base.count=1;
    strcpy(base.users[0].name,"admin");
    other=base;
    other.count=2;
    strcpy(other.users[1].name,"guest");
    s3_account_monitor_init(&monitor);
    assert(s3_account_monitor_approve_baseline(&monitor,&base,true));
    assert(s3_account_monitor_observe(&monitor,&other)==S3_MONITOR_STAGED);
    s3_alert_outbox_init(&outbox,&monitor);
}

int main(void)
{
    unsigned cases=0U;
    unsigned successful=0U,blocked=0U;
    for(unsigned delivered_pattern=0;delivered_pattern<256U;++delivered_pattern)
    for(unsigned revoked_pattern=0;revoked_pattern<256U;++revoked_pattern) {
        fixture();
        uint64_t now=0U;
        uint64_t old_attempt=0U;
        bool acknowledged=false;
        for(unsigned k=0;k<8U;++k) {
            s3_outbox_ticket_t ticket={0}, stale={0};
            s3_account_alert_t event={0};
            assert(s3_alert_outbox_poll(&outbox,now)==S3_OUTBOX_READY);
            assert(s3_alert_outbox_claim(&outbox,now,&ticket,&event));
            assert(ticket.id>old_attempt);
            assert(event.token==ticket.event_token);
            assert(strcmp(event.name,"guest")==0);
            stale.id=old_attempt;
            stale.event_token=ticket.event_token;
            assert(!s3_alert_outbox_complete(&outbox,stale,true,true,now));
            const bool delivered=((delivered_pattern>>k)&1U)!=0U;
            const bool revoked=((revoked_pattern>>k)&1U)!=0U;
            if (revoked) assert(s3_alert_outbox_revoke(&outbox,ticket));
            assert(!s3_alert_outbox_complete(&outbox,ticket,true,false,now));
            assert(monitor.baseline.count==1U);
            assert(s3_alert_outbox_complete(&outbox,ticket,delivered,true,now));
            assert(monitor.baseline.count==(delivered&&!revoked?2U:1U));
            old_attempt=ticket.id;
            if(delivered&&!revoked) {
                acknowledged=true;
                assert(s3_alert_outbox_poll(&outbox,now)==S3_OUTBOX_IDLE);
                break;
            }
            if(k==7U) {
                assert(s3_alert_outbox_poll(&outbox,now)==S3_OUTBOX_EXHAUSTED);
            } else {
                assert(s3_alert_outbox_poll(&outbox,now)==S3_OUTBOX_WAIT);
                if(expected_delays[k]>0U) {
                    assert(s3_alert_outbox_poll(&outbox,
                           now+expected_delays[k]-1U)==S3_OUTBOX_WAIT);
                }
                now+=expected_delays[k];
            }
        }
        if(acknowledged) ++successful;
        else {++blocked;assert(monitor.pending_count==1U);}
        ++cases;
    }
    assert(cases==65536U);
    printf("S3_M2B1_INDEPENDENT_MATRIX_PASS cases=%u success=%u retained=%u\n",
           cases,successful,blocked);
    return 0;
}
