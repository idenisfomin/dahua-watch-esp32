#include "s3_n2_checkpoint.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static s3_account_monitor_t live, scratch;
static s3_n2_checkpoint_t checkpoint;
static struct {
    s3_account_monitor_t saved;
    uint64_t generation;
    uint64_t call_count;
    bool succeed;
    bool fake_ambiguous_commit;
} store;

static users_snapshot_t baseline(void)
{
    users_snapshot_t s={0};
    s.validated_complete=1; /* SYNTHETIC, not the real Dahua parser */
    s.count=1;
    strcpy(s.users[0].name,"admin");
    strcpy(s.users[0].group,"admin");
    return s;
}

static users_snapshot_t added_one(void)
{
    users_snapshot_t s=baseline();
    s.count=2;
    strcpy(s.users[1].name,"guest");
    strcpy(s.users[1].group,"user");
    return s;
}

static bool persist(void *ctx,uint64_t generation,
                    const s3_account_monitor_t *proposed)
{
    (void)ctx;
    ++store.call_count;
    if(store.succeed || store.fake_ambiguous_commit) {
        store.saved=*proposed;
        store.generation=generation;
    }
    return store.succeed;
}

static void setup(bool save_succeeds)
{
    memset(&store,0,sizeof(store));
    store.succeed=save_succeeds;
    s3_account_monitor_init(&live);
    memset(&scratch,0xcc,sizeof(scratch));
    assert(s3_n2_checkpoint_init(&checkpoint,&live,&scratch,0,
                                  persist,NULL));
    for(size_t i=0;i<sizeof(scratch);++i)
        assert(((unsigned char *)&scratch)[i]==0);
}

static void test_initialization_approve(void)
{
    assert(!s3_n2_checkpoint_init(NULL,&live,&scratch,0,persist,NULL));
    assert(!s3_n2_checkpoint_init(&checkpoint,&live,&live,0,persist,NULL));
    assert(!s3_n2_checkpoint_init(&checkpoint,&live,&scratch,0,NULL,NULL));

    setup(true);
    users_snapshot_t incomplete=baseline();
    incomplete.validated_complete=0;
    assert(s3_n2_checkpoint_approve(&checkpoint,&incomplete,true)==S3_N2_INVALID);
    assert(store.call_count==0 && !live.approved);
    const users_snapshot_t base=baseline();
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,false)==S3_N2_INVALID);
    assert(store.call_count==0 && !live.approved);
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    assert(store.generation==1);
    assert(checkpoint.committed_sequence==1);
    assert(store.saved.approved && live.approved);
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_INVALID);
    assert(store.call_count==1);

    setup(false);
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_STORE_AMBIGUOUS);
    assert(!live.approved && live.baseline.count==0);
    assert(store.generation==0 && store.call_count==1);
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_BLOCKED);
    puts("N2A_INITIAL_APPROVE_DURABLE_BEFORE_RAM_PASS");
}

static void test_stage_and_ack(void)
{
    setup(true);
    const users_snapshot_t base=baseline();
    const users_snapshot_t next=added_one();
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    const uint64_t start_seq=checkpoint.committed_sequence;
    store.succeed=false;
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_STORE_AMBIGUOUS);
    assert(checkpoint.blocked);
    assert(live.pending_count==0);
    assert(live.baseline.count==1);
    assert(store.generation==start_seq);

    /* Simulated recovery from trusted mock saved state: no flash involved. */
    live=store.saved;
    assert(s3_n2_checkpoint_init(&checkpoint,&live,&scratch,
                                  store.generation,persist,NULL));
    store.succeed=true;
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_COMMITTED);
    assert(live.pending_count==1);
    assert(live.baseline.count==1);
    const uint64_t staged_seq=checkpoint.committed_sequence;
    s3_account_alert_t alert;
    assert(s3_account_monitor_peek(&live,&alert));
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_BUSY);
    assert(s3_n2_checkpoint_ack(&checkpoint,alert.token,false)==S3_N2_INVALID);
    assert(s3_n2_checkpoint_ack(&checkpoint,alert.token+1,true)==S3_N2_INVALID);
    assert(checkpoint.committed_sequence==staged_seq);
    assert(store.call_count==3);

    store.succeed=false;
    assert(s3_n2_checkpoint_ack(&checkpoint,alert.token,true)==S3_N2_STORE_AMBIGUOUS);
    assert(live.baseline.count==1 && live.pending_count==1);
    assert(live.pending_head==0);
    assert(store.generation==staged_seq);
    assert(s3_n2_checkpoint_ack(&checkpoint,alert.token,true)==S3_N2_BLOCKED);

    live=store.saved; /* model reboot/restore */
    store.succeed=true;
    assert(s3_n2_checkpoint_init(&checkpoint,&live,&scratch,
                                  store.generation,persist,NULL));
    assert(s3_account_monitor_peek(&live,&alert));
    assert(s3_n2_checkpoint_ack(&checkpoint,alert.token,true)==S3_N2_COMMITTED);
    assert(live.baseline.count==2);
    assert(live.pending_count==0);
    assert(store.saved.baseline.count==2);
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_NO_CHANGE);
    puts("N2A_FAIL_CLOSED_STAGE_ACK_MOCK_REBOOT_PASS");
}

static void test_two_alerts(void)
{
    setup(true);
    const users_snapshot_t base=baseline();
    users_snapshot_t next=added_one();
    next.count=3;
    strcpy(next.users[2].name,"operator");
    strcpy(next.users[2].group,"user");
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_COMMITTED);
    assert(live.pending_count==2 && live.baseline.count==1);
    s3_account_alert_t first,second;
    assert(s3_account_monitor_peek(&live,&first));
    assert(s3_n2_checkpoint_ack(&checkpoint,first.token,true)==S3_N2_COMMITTED);
    assert(live.pending_count==2 && live.pending_head==1);
    assert(live.baseline.count==1 && store.saved.baseline.count==1);
    assert(s3_account_monitor_peek(&live,&second));
    assert(second.token!=first.token);
    assert(s3_n2_checkpoint_ack(&checkpoint,second.token,true)==S3_N2_COMMITTED);
    assert(live.baseline.count==3 && live.pending_count==0);
    assert(store.saved.baseline.count==3 && store.saved.pending_count==0);
    puts("N2A_TWO_ACKS_BEFORE_BASELINE_PASS");
}

static void test_ambiguous_commit(void)
{
    setup(true);
    const users_snapshot_t base=baseline();
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    store.succeed=false;
    store.fake_ambiguous_commit=true;
    const users_snapshot_t next=added_one();
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_STORE_AMBIGUOUS);
    assert(live.pending_count==0 && live.baseline.count==1);
    assert(store.saved.pending_count==1 && store.generation==2);
    assert(checkpoint.blocked);  /* do not reissue the operation */
    live=store.saved;
    assert(s3_n2_checkpoint_init(&checkpoint,&live,&scratch,
                                  store.generation,persist,NULL));
    assert(live.pending_count==1); /* may recover already committed state */
    puts("N2A_ACK_LOST_STORAGE_COMMIT_AMBIGUITY_PASS");
}

static void test_corrupt_recovered_shape(void)
{
    setup(true);
    live.pending_count=S3_MONITOR_MAX_PENDING+1U;
    assert(!s3_n2_checkpoint_init(&checkpoint,&live,&scratch,1,
                                  persist,NULL));
    setup(true);
    const users_snapshot_t base=baseline(),next=added_one();
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_COMMITTED);
    live.pending[0].token=UINT64_MAX;
    assert(!s3_n2_checkpoint_init(&checkpoint,&live,&scratch,2,
                                  persist,NULL));
    setup(true);
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    assert(s3_n2_checkpoint_observe(&checkpoint,&next)==S3_N2_COMMITTED);
    live.pending_head=live.pending_count+1U;
    assert(!s3_n2_checkpoint_init(&checkpoint,&live,&scratch,2,
                                  persist,NULL));
    setup(true);
    assert(s3_n2_checkpoint_approve(&checkpoint,&base,true)==S3_N2_COMMITTED);
    live.baseline.count=DAHUA_MAX_USERS+1U;
    assert(!s3_n2_checkpoint_init(&checkpoint,&live,&scratch,1,
                                  persist,NULL));
    puts("N2A_CORRUPTED_RECOVERY_SHAPE_REJECTED_PASS");
}

static void test_overflow(void)
{
    setup(true);
    checkpoint.committed_sequence=UINT64_MAX;
    assert(s3_n2_checkpoint_approve(&checkpoint,&(users_snapshot_t){0},
                                    true)==S3_N2_BLOCKED);
    assert(checkpoint.blocked);
    assert(!live.approved);
    puts("N2A_SEQUENCE_OVERFLOW_FAIL_CLOSED_PASS");
}

int main(void)
{
    test_initialization_approve();
    test_stage_and_ack();
    test_two_alerts();
    test_ambiguous_commit();
    test_corrupt_recovered_shape();
    test_overflow();
    puts("S3_N2A_CHECKPOINT_HOST_PASS: NO Flash/atomic NVS claims");
    return 0;
}
