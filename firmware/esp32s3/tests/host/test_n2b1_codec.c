#include "s3_n2b1_codec.h"
#include "s3_n2_checkpoint.h"
#include "s3_alert_outbox.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static s3_account_monitor_t live, scratch, restored, invalid_state;
static uint8_t image[S3_N2B1_MAX_BYTES+1], mutated[S3_N2B1_MAX_BYTES+1];
static size_t image_len;
static s3_n2_checkpoint_t txn;
static s3_alert_outbox_t delivery;
static struct {
    uint8_t bytes[S3_N2B1_MAX_BYTES];
    size_t length;
    uint64_t gen;
    unsigned persist_calls, ack_calls;
    bool success, ambiguous;
} memory_store;

static users_snapshot_t accounts(size_t n) {
    users_snapshot_t s={0};
    s.count=n; s.validated_complete=1; /* Synthetic complete fixture. */
    strcpy(s.users[0].name,"admin"); strcpy(s.users[0].group,"admin");
    if(n>1) {strcpy(s.users[1].name,"Guest");strcpy(s.users[1].group,"user");}
    if(n>2) {strcpy(s.users[2].name,"operator");strcpy(s.users[2].group,"user");}
    return s;
}
static void empty_monitor(void) { s3_account_monitor_init(&live); }
static void baseline(void) {
    const users_snapshot_t s=accounts(1);
    assert(s3_account_monitor_approve_baseline(&live,&s,true));
}
static void staged(size_t n) {
    const users_snapshot_t s=accounts(n);
    assert(s3_account_monitor_observe(&live,&s)==S3_MONITOR_STAGED);
}
static void encode(void) {
    assert(s3_n2b1_encode(&live,9,12,image,sizeof(image),&image_len));
}
static void restored_ok(void) {
    assert(s3_n2b1_decode(image,image_len,9,12,&restored));
}
static void zeroed(void) {
    const unsigned char *p=(const unsigned char *)&restored;
    for(size_t i=0;i<sizeof(restored);++i) assert(p[i]==0);
}
static void bad_wire(size_t offset, unsigned char xor_value) {
    memcpy(mutated,image,image_len);
    mutated[offset]^=xor_value;
    assert(!s3_n2b1_decode(mutated,image_len,9,12,&restored));
    zeroed();
}
static void no_encode(const s3_account_monitor_t *s) {
    size_t n=999;
    assert(!s3_n2b1_encode(s,9,12,mutated,sizeof(mutated),&n));
    assert(n==0);
}
static void test_roundtrip(void) {
    empty_monitor();
    size_t n=0;
    assert(s3_n2b1_encode(&live,1,1,image,sizeof(image),&n));
    assert(n==40);
    unsigned char golden[40]={'D','G','C','P',1};
    golden[8]=1;golden[16]=1;golden[24]=1;
    assert(memcmp(image,golden,n)==0);
    assert(s3_n2b1_decode(image,n,1,1,&restored));
    assert(!restored.approved && restored.next_token==1);
    baseline();encode();restored_ok();
    assert(restored.approved && restored.baseline.count==1 && image_len==120);
    staged(3);encode();restored_ok();
    assert(restored.baseline.count==1 && restored.candidate.count==3 &&
           restored.pending_count==2 && restored.pending_head==0);
    const uint64_t t1=live.pending[0].token,t2=live.pending[1].token;
    assert(t2==t1+1);
    assert(s3_account_monitor_ack(&live,t1,true));
    encode();restored_ok();
    assert(restored.pending_head==1 && restored.pending[0].token==t1 &&
           restored.pending[1].token==t2 && restored.baseline.count==1);
    assert(s3_account_monitor_ack(&live,t2,true));
    encode();restored_ok();
    assert(restored.baseline.count==3 && restored.pending_count==0 &&
           restored.candidate.count==0);
    puts("N2B1_O01_O02_O03_O04_ROUNDTRIP_PASS");
}
static void test_canonical(void) {
    empty_monitor();baseline();encode();
    memcpy(mutated,image,image_len);
    live.baseline.users[0].name[29]='Z';
    live.baseline.users[0].group[47]='Z';
    encode();
    assert(memcmp(mutated,image,image_len)==0);
    bad_wire(46,0x20); /* forbidden nonzero after name NUL */
    puts("N2B1_O05_O11_CANONICAL_PASS");
}
static void test_malformed(void) {
    empty_monitor();baseline();staged(2);encode();
    const size_t n=image_len;
    for(size_t i=0;i<n;++i) {
        assert(!s3_n2b1_decode(image,i,9,12,&restored));zeroed();
    }
    memcpy(mutated,image,n);
    mutated[n]=1;
    assert(!s3_n2b1_decode(mutated,n+1,9,12,&restored));zeroed();
    const size_t header[]={0,4,5,6,7,8,16,24,32,34,36,38};
    for(size_t i=0;i<sizeof(header)/sizeof(header[0]);++i)
        bad_wire(header[i],0x80);
    assert(!s3_n2b1_decode(image,n,8,12,&restored));zeroed();
    assert(!s3_n2b1_decode(image,n,9,11,&restored));zeroed();
    assert(!s3_n2b1_decode(NULL,n,9,12,&restored));zeroed();
    assert(!s3_n2b1_decode(image,n,9,12,NULL));
    bad_wire(40,'a'^'!');
    memcpy(mutated,image,n);
    memset(mutated+40,'z',32);
    assert(!s3_n2b1_decode(mutated,n,9,12,&restored));zeroed();
    /* baseline 1*80; candidate 2*80; pending begins at 280. */
    const size_t pending=40+80+160;
    bad_wire(pending,(unsigned char)live.pending[0].token); /* zero token */
    bad_wire(pending+8,0x80); /* bad kind */
    bad_wire(pending,0x80); /* token beyond next */
    memcpy(mutated,image,n);
    mutated[38]=1; /* head>=pending_count */
    assert(!s3_n2b1_decode(mutated,n,9,12,&restored));zeroed();
    memcpy(mutated,image,n);mutated[36]=129;
    assert(!s3_n2b1_decode(mutated,n,9,12,&restored));zeroed();
    invalid_state=live;invalid_state.pending_head=1;no_encode(&invalid_state);
    invalid_state=live;invalid_state.candidate.count=0;no_encode(&invalid_state);
    invalid_state=live;invalid_state.pending_count=129;no_encode(&invalid_state);
    invalid_state=live;invalid_state.pending[0].token=0;no_encode(&invalid_state);
    invalid_state=live;invalid_state.pending[0].old_group[0]='X';no_encode(&invalid_state);
    invalid_state=live;invalid_state.baseline.users[0].name[0]='!';no_encode(&invalid_state);
    invalid_state=live;invalid_state.baseline.count=2;
    strcpy(invalid_state.baseline.users[1].name,"ADMIN");
    no_encode(&invalid_state);
    s3_account_monitor_init(&invalid_state);invalid_state.next_token=2;
    no_encode(&invalid_state);
    no_encode(NULL);
    size_t output=42;
    assert(!s3_n2b1_encode(&live,9,12,mutated,n-1,&output));
    assert(output==0);
    puts("N2B1_O06_O07_O08_O09_O10_O12_O13_O14_O15_O16_BAD_INPUT_PASS");
}
static void test_mutations(void) {
    empty_monitor();baseline();staged(2);encode();
    const size_t n=image_len;
    unsigned accepted_shape_only=0,rejected=0;
    for(unsigned i=0;i<2000;++i) {
        memcpy(mutated,image,n);
        mutated[(i*73U)%n]^=(unsigned char)(1U<<(i%8U));
        if(s3_n2b1_decode(mutated,n,9,12,&restored)) {
            ++accepted_shape_only; /* NOT authenticated: MAC absent */
            size_t written=0;
            uint8_t canonical[S3_N2B1_MAX_BYTES];
            assert(s3_n2b1_encode(&restored,9,12,canonical,sizeof(canonical),&written));
            assert(written==n && memcmp(canonical,mutated,n)==0);
        } else {++rejected;zeroed();}
    }
    assert(rejected>0);
    printf("N2B1_O17_MUTATIONS_PASS rejected=%u shape_only=%u\n",
           rejected,accepted_shape_only);
}
static void test_full_capacity(void) {
    s3_account_monitor_init(&invalid_state);
    invalid_state.approved=true;
    invalid_state.baseline.count=DAHUA_MAX_USERS;
    invalid_state.baseline.validated_complete=1;
    invalid_state.candidate.count=DAHUA_MAX_USERS;
    invalid_state.candidate.validated_complete=1;
    invalid_state.pending_count=S3_MONITOR_MAX_PENDING;
    invalid_state.next_token=1U+S3_MONITOR_MAX_PENDING;
    for(unsigned i=0;i<DAHUA_MAX_USERS;++i) {
        snapshot_user_t *a=&invalid_state.baseline.users[i];
        snapshot_user_t *b=&invalid_state.candidate.users[i];
        snprintf(a->name,sizeof(a->name),"A%02u",i);
        snprintf(b->name,sizeof(b->name),"B%02u",i);
        strcpy(a->group,"read");
        strcpy(b->group,"write");
        s3_account_alert_t *rm=&invalid_state.pending[i];
        rm->token=i+1U;rm->kind=S3_ALERT_REMOVED;
        strcpy(rm->name,a->name);
        strcpy(rm->old_group,a->group);
        s3_account_alert_t *add=&invalid_state.pending[i+DAHUA_MAX_USERS];
        add->token=i+1U+DAHUA_MAX_USERS;
        add->kind=S3_ALERT_ADDED;
        strcpy(add->name,b->name);
        strcpy(add->new_group,b->group);
    }
    size_t n=0;
    assert(s3_n2b1_encode(&invalid_state,9,12,image,sizeof(image),&n));
    assert(n==S3_N2B1_MAX_BYTES);
    assert(s3_n2b1_decode(image,n,9,12,&restored));
    assert(restored.pending_count==128 && restored.candidate.count==64);
    n=1;
    assert(!s3_n2b1_encode(&invalid_state,9,12,mutated,
                           S3_N2B1_MAX_BYTES-1U,&n));
    assert(n==0);
    invalid_state.pending[1].token=invalid_state.pending[0].token;
    no_encode(&invalid_state);
    invalid_state.pending[1].token=5; /* non-consecutive token gap */
    no_encode(&invalid_state);
    puts("N2B1_MAXIMUM_CAPACITY_AND_DUPLICATE_TOKEN_PASS");
}
static bool lying_ack(void *ctx,uint64_t token) {
    (void)ctx;(void)token;
    return true; /* deliberate broken callback: no M1 advancement */
}
static void test_callback_must_consume(void) {
    empty_monitor();baseline();staged(2);
    s3_alert_outbox_init(&delivery,&live);
    assert(s3_alert_outbox_set_ack_callback(&delivery,lying_ack,NULL));
    s3_outbox_ticket_t ticket;s3_account_alert_t alert;
    assert(s3_alert_outbox_claim(&delivery,100,&ticket,&alert));
    assert(!s3_alert_outbox_complete(&delivery,ticket,true,true,101));
    assert(delivery.fault && live.pending_head==0 && live.pending_count==1);
    puts("N2B1_CALLBACK_LIES_FAIL_CLOSED_PASS");
}

static bool persist(void *ctx,uint64_t gen,const s3_account_monitor_t *m) {
    (void)ctx;++memory_store.persist_calls;
    if(!memory_store.success && !memory_store.ambiguous) return false;
    size_t written=0;
    if(!s3_n2b1_encode(m,9,gen,memory_store.bytes,
                       sizeof(memory_store.bytes),&written)) return false;
    memory_store.length=written;memory_store.gen=gen;
    return memory_store.success;
}
static bool ack(void *ctx,uint64_t token) {
    ++memory_store.ack_calls;
    return s3_n2_checkpoint_ack((s3_n2_checkpoint_t *)ctx,token,true)==
           S3_N2_COMMITTED;
}
static void setup_txn(void) {
    memset(&memory_store,0,sizeof(memory_store));memory_store.success=true;
    empty_monitor();
    assert(s3_n2_checkpoint_init(&txn,&live,&scratch,0,persist,NULL));
    const users_snapshot_t b=accounts(1),n=accounts(3);
    assert(s3_n2_checkpoint_approve(&txn,&b,true)==S3_N2_COMMITTED);
    assert(s3_n2_checkpoint_observe(&txn,&n)==S3_N2_COMMITTED);
    assert(memory_store.gen==2);
    assert(s3_n2b1_decode(memory_store.bytes,memory_store.length,9,2,&restored));
    assert(restored.pending_count==2);
    s3_alert_outbox_init(&delivery,&live);
    assert(s3_alert_outbox_set_ack_callback(&delivery,ack,&txn));
    assert(!s3_alert_outbox_set_ack_callback(&delivery,ack,&txn));
}
static void test_persist_before_ack(void) {
    setup_txn();
    s3_outbox_ticket_t ticket; s3_account_alert_t alert;
    assert(s3_alert_outbox_claim(&delivery,100,&ticket,&alert));
    assert(!s3_alert_outbox_complete(&delivery,ticket,true,false,101));
    assert(memory_store.ack_calls==0 && live.baseline.count==1);
    s3_outbox_ticket_t stale=ticket; ++stale.id;
    assert(!s3_alert_outbox_complete(&delivery,stale,true,true,101));
    assert(s3_alert_outbox_complete(&delivery,ticket,true,true,102));
    assert(memory_store.gen==3 && memory_store.ack_calls==1);
    assert(live.baseline.count==1 && live.pending_head==1);
    assert(s3_alert_outbox_claim(&delivery,200,&ticket,&alert));
    assert(s3_alert_outbox_complete(&delivery,ticket,true,true,201));
    assert(memory_store.gen==4 && live.baseline.count==3 &&
           live.pending_count==0);
    assert(s3_n2b1_decode(memory_store.bytes,memory_store.length,9,4,&restored));
    assert(restored.baseline.count==3 && restored.pending_count==0);
    puts("N2B1_O19_O21_PERSIST_FIRST_ACK_PASS");
}
static void test_ambiguous_and_revoked(void) {
    setup_txn();
    s3_outbox_ticket_t ticket; s3_account_alert_t alert;
    assert(s3_alert_outbox_claim(&delivery,100,&ticket,&alert));
    memory_store.success=false;memory_store.ambiguous=true;
    assert(!s3_alert_outbox_complete(&delivery,ticket,true,true,101));
    assert(txn.blocked && delivery.fault);
    assert(live.baseline.count==1 && live.pending_head==0);
    assert(memory_store.gen==3 && memory_store.ack_calls==1);
    assert(!s3_alert_outbox_complete(&delivery,ticket,true,true,102));
    assert(memory_store.ack_calls==1);

    setup_txn();
    assert(s3_alert_outbox_claim(&delivery,100,&ticket,&alert));
    assert(s3_alert_outbox_revoke(&delivery,ticket));
    assert(s3_alert_outbox_complete(&delivery,ticket,true,true,101));
    assert(memory_store.ack_calls==0 && live.pending_head==0);
    assert(s3_alert_outbox_poll(&delivery,200)==S3_OUTBOX_WAIT);
    puts("N2B1_O18_O20_O21_FAIL_CLOSED_PASS");
}
int main(void) {
    test_roundtrip();test_canonical();test_malformed();test_mutations();
    test_full_capacity();test_callback_must_consume();
    test_persist_before_ack();test_ambiguous_and_revoked();
    puts("S3_N2B1_HOST_PASS_NO_FLASH_NO_CRYPTO");
    return 0;
}
