#include "s3_tg_bootstrap_model.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static s3_tg_boot_model_t model;
static s3_tg_boot_record_t input;
static s3_tg_boot_record_t stored;
static uint64_t stored_cursor;
static unsigned writes,reads,seeds,cursor_reads;
static bool fail_write,fail_read,fail_seed,fail_cursor;
static bool corrupt_token,corrupt_owner,corrupt_generation;
static bool mismatch_cursor;

static void reset(void)
{
    s3_tg_boot_model_init(&model);
    memset(&input,0,sizeof(input));
    memset(&stored,0,sizeof(stored));
    input.provisioning_generation=8;
    input.owner_user_id=110001;
    input.owner_private_chat_id=110001;
    input.verified_initial_cursor=42;
    strcpy(input.bot_token,"12345:FAKE_ONLY");
    stored_cursor=0;
    writes=reads=seeds=cursor_reads=0;
    fail_write=fail_read=fail_seed=fail_cursor=false;
    corrupt_token=corrupt_owner=corrupt_generation=mismatch_cursor=false;
}
static bool write_cred(void *ctx,const s3_tg_boot_record_t *record)
{
    (void)ctx; ++writes;
    if (fail_write) return false;
    stored=*record;
    return true;
}
static bool read_cred(void *ctx,s3_tg_boot_record_t *out)
{
    (void)ctx; ++reads;
    if (fail_read) return false;
    *out=stored;
    if(corrupt_token) out->bot_token[5]='X';
    if(corrupt_owner) ++out->owner_user_id;
    if(corrupt_generation) ++out->provisioning_generation;
    return true;
}
static bool seed(void *ctx,uint64_t gen,int64_t owner,
                 int64_t chat,uint64_t cursor)
{
    (void)ctx; ++seeds;
    assert(gen==8 && owner==110001 && chat==110001 && cursor==42);
    if(fail_seed) return false;
    stored_cursor=cursor;
    return true;
}
static bool read_cursor(void *ctx,uint64_t gen,int64_t owner,
                        int64_t chat,uint64_t *out)
{
    (void)ctx; ++cursor_reads;
    assert(gen==8 && owner==110001 && chat==110001 && out);
    if(fail_cursor) return false;
    *out=stored_cursor+(mismatch_cursor?1U:0U);
    return true;
}
static const s3_tg_boot_io_t io={
    .context=NULL,.write_credentials=write_cred,.read_credentials=read_cred,
    .seed_cursor=seed,.read_cursor=read_cursor
};
static bool staged_secret_zero(void)
{
    const unsigned char *bytes=(const unsigned char *)&model.staged;
    for(size_t i=0;i<sizeof(model.staged);++i)
        if(bytes[i]!=0) return false;
    return true;
}
static void begin(void)
{
    assert(s3_tg_boot_model_stage(&model,&input,7,true,true));
    assert(model.state==S3_TG_BOOT_STAGED);
    assert(strcmp(model.staged.bot_token,"12345:FAKE_ONLY")==0);
}
static void rejected_after_fault(void)
{
    assert(model.state==S3_TG_BOOT_FAULT);
    assert(staged_secret_zero());
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
}
static void gating(void)
{
    reset();
    assert(!s3_tg_boot_model_stage(&model,&input,7,false,true));
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,false));
    assert(writes==0 && seeds==0 && model.state==S3_TG_BOOT_DISARMED);
    assert(!s3_tg_boot_production_admitted());
    puts("P01_NO_OWNER_PHYSICAL_PROOFS_NO_WRITES_PASS");
}
static void invalid(void)
{
    reset();input.owner_user_id=0;
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();input.owner_private_chat_id=-10;
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();input.owner_user_id=INT64_C(4503599627370496);
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();input.verified_initial_cursor=0;
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();input.verified_initial_cursor=UINT64_MAX;
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();input.provisioning_generation=7;
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();input.bot_token[0]='\0';
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();memset(input.bot_token,'Z',sizeof(input.bot_token));
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    reset();assert(!s3_tg_boot_model_stage(&model,&input,UINT64_MAX,true,true));
    assert(writes==0 && seeds==0);
    puts("P02_INVALID_TOKEN_IDS_GENERATION_CURSOR_REJECT_PASS");
}
static void success(void)
{
    reset();begin();
    assert(s3_tg_boot_model_commit(&model,&io));
    assert(model.state==S3_TG_BOOT_HOST_READY && model.committed_generation==8);
    assert(writes==1 && reads==1 && seeds==1 && cursor_reads==1);
    assert(stored_cursor==42 && staged_secret_zero());
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    assert(!s3_tg_boot_production_admitted());
    puts("P03_P07_HOST_READY_ONLY_ONE_SHOT_PASS");
}
static void fail_first_phase(void)
{
    reset();begin();fail_write=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(reads==0 && seeds==0);
    rejected_after_fault();

    reset();begin();fail_read=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(writes==1 && reads==1 && seeds==0);
    rejected_after_fault();

    reset();begin();corrupt_token=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(seeds==0); rejected_after_fault();

    reset();begin();corrupt_owner=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(seeds==0); rejected_after_fault();

    reset();begin();corrupt_generation=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(seeds==0); rejected_after_fault();
    puts("P04_P05_CREDENTIALS_WRITE_READBACK_FAULT_PASS");
}
static void fail_second_phase(void)
{
    reset();begin();fail_seed=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(seeds==1 && cursor_reads==0);
    rejected_after_fault();

    reset();begin();fail_cursor=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(seeds==1 && cursor_reads==1 && stored_cursor==42);
    rejected_after_fault();

    reset();begin();mismatch_cursor=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(seeds==1 && cursor_reads==1);
    rejected_after_fault();
    puts("P06_CURSOR_PARTIAL_COMMIT_NEVER_READY_PASS");
}
static void reentry_fault(void)
{
    reset();begin();
    assert(!s3_tg_boot_model_stage(&model,&input,7,true,true));
    rejected_after_fault();
    assert(writes==0 && seeds==0);

    reset();begin();
    assert(!s3_tg_boot_model_commit(&model,NULL));
    rejected_after_fault();
    assert(writes==0 && seeds==0);
    puts("P07_RESTAGE_MISSING_CALLBACKS_STICKY_FAULT_PASS");
}
static void reboot(void)
{
    reset();begin();fail_cursor=true;
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(stored_cursor==42); /* cursor may already exist */
    s3_tg_boot_model_init(&model);
    assert(model.state==S3_TG_BOOT_DISARMED && staged_secret_zero());
    assert(!s3_tg_boot_model_commit(&model,&io));
    assert(!s3_tg_boot_production_admitted());
    puts("P08_P09_RESET_ZEROIZES_NO_NETWORK_ADMISSION_PASS");
}
int main(void)
{
    gating();invalid();success();fail_first_phase();fail_second_phase();
    reentry_fault();reboot();
    puts("S3_TGCM3_PROVISIONING_MODEL_ALL_PASS");
    return 0;
}
