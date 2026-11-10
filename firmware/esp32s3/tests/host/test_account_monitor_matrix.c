/* Independent exhaustive account-diff oracle; no ESP32, no Dahua I/O. */
#include "s3_account_monitor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static s3_account_monitor_t owner;
static const char *const names[]={"alpha","bravo","charlie"};

static void entry(users_snapshot_t *s,const char *name,const char *group)
{
    assert(s->count<DAHUA_MAX_USERS);
    snapshot_user_t *u=&s->users[s->count++];
    strcpy(u->name,name);
    strcpy(u->group,group);
}
static unsigned bitcount(unsigned n)
{
    unsigned total=0;
    while(n) {total+=n&1U; n>>=1U;}
    return total;
}
int main(void)
{
    unsigned cases=0,events=0;
    for(unsigned base_mask=0;base_mask<8;++base_mask) {
        users_snapshot_t baseline={0};
        baseline.validated_complete=1;
        entry(&baseline,"admin","admin");
        for(unsigned i=0;i<3;++i) if(base_mask&(1U<<i))
            entry(&baseline,names[i],"user");
        for(unsigned target_mask=0;target_mask<8;++target_mask)
        for(unsigned group_mask=0;group_mask<8;++group_mask)
        for(unsigned admin_changed=0;admin_changed<2;++admin_changed) {
            users_snapshot_t target={0};
            target.validated_complete=1;
            entry(&target,"admin",admin_changed?"supervisor":"admin");
            for(unsigned i=0;i<3;++i) if(target_mask&(1U<<i))
                entry(&target,names[i],
                      (group_mask&(1U<<i))?"operator":"user");
            unsigned missing=bitcount(base_mask&~target_mask&7U);
            unsigned added=bitcount(target_mask&~base_mask&7U);
            unsigned changed=bitcount(base_mask&target_mask&group_mask);
            unsigned expected=missing+added+changed+admin_changed;
            s3_account_monitor_init(&owner);
            assert(s3_account_monitor_approve_baseline(&owner,&baseline,true));
            s3_monitor_result_t rc=s3_account_monitor_observe(&owner,&target);
            assert(rc==(expected?S3_MONITOR_STAGED:S3_MONITOR_NO_CHANGE));
            assert(owner.pending_count==expected);
            assert(memcmp(&owner.baseline,&baseline,sizeof(baseline))==0);
            for(unsigned event=0;event<expected;++event) {
                s3_account_alert_t copy;
                assert(s3_account_monitor_peek(&owner,&copy));
                assert(!s3_account_monitor_ack(&owner,copy.token,false));
                assert(!s3_account_monitor_ack(&owner,copy.token+1U,true));
                assert(memcmp(&owner.baseline,&baseline,sizeof(baseline))==0);
                assert(s3_account_monitor_ack(&owner,copy.token,true));
                if(event+1U<expected)
                    assert(memcmp(&owner.baseline,&baseline,sizeof(baseline))==0);
                ++events;
            }
            assert(memcmp(&owner.baseline,&target,sizeof(target))==0);
            assert(owner.pending_count==0);
            assert(s3_account_monitor_observe(&owner,&target)==
                   S3_MONITOR_NO_CHANGE);
            ++cases;
        }
    }
    printf("S3_ACCOUNT_MATRIX_PASS cases=%u notifications=%u; model-only\n",
           cases,events);
    return 0;
}
