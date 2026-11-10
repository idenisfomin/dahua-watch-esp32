/*
 * Independent AD1 safety oracle. No live target, no RPC, no credentials.
 * Assertions exercise MODEL intents only; NOT a production admission test.
 */
#include "s3_autodelete_model.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static s3_ad_model_t model;
static users_snapshot_t approved;
static users_snapshot_t observed;
static char intent[DAHUA_MAX_NAME];
static uint64_t token;

static void put(users_snapshot_t *s, const char *name, const char *group)
{
    assert(s->count<DAHUA_MAX_USERS);
    assert(strlen(name)<DAHUA_MAX_NAME);
    assert(strlen(group)<sizeof(s->users[0].group));
    snapshot_user_t *u=&s->users[s->count++];
    memset(u,0,sizeof(*u));
    strcpy(u->name,name);
    strcpy(u->group,group);
}
static void start(void)
{
    s3_ad_model_init(&model);
    memset(&approved,0,sizeof(approved));
    memset(&observed,0,sizeof(observed));
    put(&approved,"admin","admin");
    put(&approved,"monitor","user");
    approved.validated_complete=1;
    observed=approved;
    memset(intent,0,sizeof(intent));
    token=0;
}
static void armed(uint8_t max)
{
    assert(s3_ad_model_configure(&model,&approved,true,max));
    assert(model.state==S3_AD_OBSERVING);
}
static void bad(void)
{
    assert(model.state==S3_AD_SUSPENDED);
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
}
static void make_ready(uint64_t seq)
{
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,seq)==S3_AD_RESULT_STAGED);
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
    assert(s3_ad_model_observe(&model,&observed,seq+1U)==
           S3_AD_RESULT_SIMULATION_READY);
}
static void claim(uint64_t *out)
{
    assert(s3_ad_model_claim_simulated_intent(&model,intent,&token));
    assert(!strcmp(intent,"intruder"));
    assert(token!=0U);
    *out=token;
    assert(model.state==S3_AD_AWAITING_REOBSERVATION);
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
}
static void test_disarmed_invalid_config(void)
{
    start();
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_DISARMED);
    assert(!s3_ad_model_configure(&model,&approved,false,1));
    assert(!s3_ad_model_configure(&model,&approved,true,0));
    assert(!s3_ad_model_configure(&model,&approved,true,3));
    users_snapshot_t wrong=approved;
    wrong.count=1; /* monitor? actually admin retained: simulate replacement */
    strcpy(wrong.users[0].name,"monitor");
    assert(!s3_ad_model_configure(&model,&wrong,true,1));
    wrong=approved;
    strcpy(wrong.users[1].name,"ADMIN");
    assert(!s3_ad_model_configure(&model,&wrong,true,1));
    wrong=approved;
    wrong.validated_complete=0;
    assert(!s3_ad_model_configure(&model,&wrong,true,1));
    assert(model.state==S3_AD_DISARMED);
    armed(2);
    assert(!s3_ad_model_configure(&model,&approved,true,1));
    puts("AD01_AD02_DISARMED_CONFIG_PASS");
}
static void test_ready_and_claim(void)
{
    start();armed(2);
    make_ready(1);
    uint64_t t=0;claim(&t);
    assert(model.active_token==t);
    /* Still present after claim: never retry. */
    assert(s3_ad_model_observe(&model,&observed,3)==S3_AD_RESULT_SUSPENDED);
    bad();
    puts("AD03_AD04_AD05_AD07_ONE_SHOT_FAIL_CLOSED_PASS");
}
static void test_absent_after_claim(void)
{
    start();armed(2);make_ready(12);
    uint64_t t=0;claim(&t);
    observed=approved;
    assert(s3_ad_model_observe(&model,&observed,14)==
           S3_AD_RESULT_ABSENT_NOT_ATTRIBUTED);
    assert(model.state==S3_AD_OBSERVING);
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
    assert(model.simulated_intents==1);
    puts("AD06_ABSENCE_NOT_ATTRIBUTED_PASS");
}
static void test_invalid_snapshots(void)
{
    start();armed(2);
    observed.validated_complete=0;
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);observed.count=0;
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);observed.users[0]=observed.users[1];observed.count=2;
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);put(&observed,"Admin","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);strcpy(observed.users[0].name,"adminx");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);put(&observed,"x/user","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    /* A possibly truncated list omitting an approved service account. */
    start();armed(2);observed.count=1;
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);strcpy(observed.users[1].group,"operator");
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    puts("AD08_INVALID_INCOMPLETE_DUP_MISSING_ADMIN_PASS");
}
static void test_protected_names_and_groups(void)
{
    static const char *reserved[]={"root","system","default","888888","666666"};
    for (size_t i=0;i<sizeof(reserved)/sizeof(reserved[0]);++i) {
        start();armed(2);put(&observed,reserved[i],"user");
        assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
        bad();
    }
    start();armed(2);put(&observed,"otheradmin","admin");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);put(&observed,"other","operator");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);put(&observed,"other","");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);put(&observed,"other","user");
    put(&observed,"another","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    puts("AD09_PROTECTED_GROUPS_NO_MASS_ACTION_PASS");
}
static void test_sequence_and_mutation(void)
{
    start();armed(2);
    make_ready(1);
    assert(s3_ad_model_observe(&model,&observed,2)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,9)==S3_AD_RESULT_STAGED);
    assert(s3_ad_model_observe(&model,&observed,8)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_STAGED);
    strcpy(observed.users[2].group,"admin");
    assert(s3_ad_model_observe(&model,&observed,2)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_STAGED);
    strcpy(observed.users[1].group,"admin");
    assert(s3_ad_model_observe(&model,&observed,2)==S3_AD_RESULT_SUSPENDED);
    bad();
    puts("AD10_AD11_STALE_AND_CHANGED_SUSPEND_PASS");
}
static void test_reordered_equivalence(void)
{
    start();armed(2);
    put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,5)==S3_AD_RESULT_STAGED);
    snapshot_user_t temp=observed.users[0];
    observed.users[0]=observed.users[2];
    observed.users[2]=temp;
    assert(s3_ad_model_observe(&model,&observed,6)==
           S3_AD_RESULT_SIMULATION_READY);
    uint64_t t=0;claim(&t);
    puts("AD12_ORDER_INDEPENDENCE_PASS");
}
static void test_epoch_limit(void)
{
    start();armed(2);
    for (uint64_t i=0;i<2;++i) {
        observed=approved;
        put(&observed,"intruder","user");
        uint64_t base=i*3U+1U;
        assert(s3_ad_model_observe(&model,&observed,base)==S3_AD_RESULT_STAGED);
        assert(s3_ad_model_observe(&model,&observed,base+1U)==S3_AD_RESULT_SIMULATION_READY);
        uint64_t t=0;claim(&t);
        observed=approved;
        assert(s3_ad_model_observe(&model,&observed,base+2U)==S3_AD_RESULT_ABSENT_NOT_ATTRIBUTED);
    }
    observed=approved;put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,7)==S3_AD_RESULT_SUSPENDED);
    bad();
    puts("AD13_EPOCH_QUOTA_PASS");
}
static void test_reset_fault_and_unverified(void)
{
    start();armed(2);make_ready(1);
    s3_ad_model_init(&model);
    assert(model.state==S3_AD_DISARMED);
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
    assert(!s3_ad_model_production_admitted());
    start();armed(2);
    observed.validated_complete=0;put(&observed,"intruder","user");
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_SUSPENDED);
    bad();
    start();armed(2);make_ready(1);
    s3_ad_model_fault(&model);
    bad();
    puts("AD14_AD15_AD16_RESET_FAULT_NONADMISSION_PASS");
}
static void test_allowlisted_service_not_targeted(void)
{
    start();armed(2);
    assert(s3_ad_model_observe(&model,&observed,1)==S3_AD_RESULT_NONE);
    assert(s3_ad_model_observe(&model,&observed,2)==S3_AD_RESULT_NONE);
    assert(!s3_ad_model_claim_simulated_intent(&model,intent,&token));
    puts("AD_ALLOWLIST_ONLY_NO_ACTION_PASS");
}
int main(void)
{
    test_disarmed_invalid_config();
    test_ready_and_claim();
    test_absent_after_claim();
    test_invalid_snapshots();
    test_protected_names_and_groups();
    test_sequence_and_mutation();
    test_reordered_equivalence();
    test_epoch_limit();
    test_reset_fault_and_unverified();
    test_allowlisted_service_not_targeted();
    puts("AD1_AUTONOMOUS_DELETE_HOST_MODEL_ALL_PASS");
    return 0;
}
