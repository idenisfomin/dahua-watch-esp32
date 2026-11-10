#include "s3_n2b_recovery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

/* Deliberately noncryptographic MOCK tag. Production MUST use real AEAD
 * and authenticated owner/anti-rollback. No secret fixtures stored. */
static uint8_t mock_tag(const s3_n2b_slot_t *s,unsigned index)
{
    return (uint8_t)((s->generation ^ s->epoch ^ s->checkpoint_id ^
                      s->schema ^ s->state ^ index ^ 0x5aU)&0xffU);
}
static void tag(s3_n2b_slot_t *s,unsigned index)
{
    memset(s->tag,0,sizeof(s->tag));
    s->tag[0]=mock_tag(s,index);
}
static bool verify(const s3_n2b_slot_t *s,unsigned index,void *ctx)
{
    if(ctx && *(bool *)ctx)return false;
    if(s->tag[0]!=mock_tag(s,index))return false;
    for (unsigned k=1;k<S3_N2B_TAG_SIZE;k++)if(s->tag[k])return false;
    return true;
}
static s3_n2b_slot_t record(uint64_t generation,uint64_t epoch,
                           uint64_t checkpoint,s3_n2b_slot_state_t state,
                           unsigned index)
{
    s3_n2b_slot_t s={0};
    s.schema=S3_N2B_SCHEMA;s.generation=generation;
    s.epoch=epoch;s.checkpoint_id=checkpoint;s.state=state;
    tag(&s,index);return s;
}
static void tests(void)
{
    s3_n2b_slot_t slots[2]={{0},{0}};
    s3_n2b_recovered_t out={0};
    assert(s3_n2b_select(slots,0,7,verify,NULL,&out)==S3_N2B_RECOVER_EMPTY);
    assert(!out.valid);
    assert(s3_n2b_select(NULL,0,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    assert(s3_n2b_select(slots,0,0,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    assert(s3_n2b_select(slots,0,7,NULL,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    assert(s3_n2b_select(slots,0,7,verify,NULL,NULL)==S3_N2B_RECOVER_BLOCKED);
    assert(s3_n2b_select(slots,1,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    assert(!out.valid);

    /* Power fails after PREPARED, but before authenticated commit marker:
     * old committed generation survives. */
    slots[0]=record(4,7,100,S3_N2B_COMMITTED,0);
    slots[1]=record(5,7,101,S3_N2B_PREPARED,1);
    assert(s3_n2b_select(slots,4,7,verify,NULL,&out)==S3_N2B_RECOVER_OK);
    assert(out.generation==4 && out.selected_slot==0 && out.checkpoint_id==100);
    assert(!s3_n2b_commit_receipt(true,false,5,4));
    assert(!s3_n2b_commit_receipt(false,true,5,4));
    assert(!s3_n2b_commit_receipt(false,false,5,4));
    assert(!s3_n2b_commit_receipt(true,true,6,4));
    assert(s3_n2b_commit_receipt(true,true,5,4));

    /* Receipt of commit marker lost, but marker actually persisted.
     * Recovery from trusted committed copy may advance; caller never
     * retries ambiguous write blindly. */
    slots[1]=record(5,7,101,S3_N2B_COMMITTED,1);
    assert(s3_n2b_select(slots,4,7,verify,NULL,&out)==S3_N2B_RECOVER_OK);
    assert(out.generation==5 && out.selected_slot==1 && out.checkpoint_id==101);
    /* The legitimate older alternate slot must not violate floor=5. */
    assert(s3_n2b_select(slots,5,7,verify,NULL,&out)==S3_N2B_RECOVER_OK);
    assert(out.generation==5);
    slots[0]=record(2,7,100,S3_N2B_COMMITTED,0);
    assert(s3_n2b_select(slots,5,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    slots[0]=record(4,7,100,S3_N2B_COMMITTED,0);
    assert(s3_n2b_select(slots,6,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    assert(s3_n2b_select(slots,5,8,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    slots[0]=record(5,7,100,S3_N2B_COMMITTED,0);
    assert(s3_n2b_select(slots,5,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    slots[0]=record(4,7,100,S3_N2B_COMMITTED,0);

    /* Any authentication failure, including older slot, BLOCKS. */
    slots[1].tag[0]^=1;
    assert(s3_n2b_select(slots,4,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    slots[1].tag[0]^=1;
    bool external_verifier_fault=true;
    assert(s3_n2b_select(slots,4,7,verify,&external_verifier_fault,&out)==S3_N2B_RECOVER_BLOCKED);
    assert(!out.valid);
    slots[1].state=(s3_n2b_slot_state_t)0xff;
    assert(s3_n2b_select(slots,4,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    slots[1]=record(5,7,101,S3_N2B_COMMITTED,1);

    /* Exhaustive mutations of epoch/schema/tag/state fail closed. */
    for (unsigned i=0;i<2000;i++) {
        s3_n2b_slot_t tmp[2]={slots[0],slots[1]};
        switch (i%4U) {
            case 0: tmp[1].epoch^=(uint64_t)(i+1U);break;
            case 1: tmp[1].schema^=(uint32_t)(i+1U);break;
            case 2: tmp[1].tag[i%S3_N2B_TAG_SIZE]^=1;break;
            default: tmp[1].state=(s3_n2b_slot_state_t)17;break;
        }
        assert(s3_n2b_select(tmp,4,7,verify,NULL,&out)==S3_N2B_RECOVER_BLOCKED);
    }
    assert(!s3_n2b_commit_receipt(true,true,0,0));
    assert(!s3_n2b_commit_receipt(true,true,UINT64_MAX,UINT64_MAX-1));
    assert(!s3_n2b_commit_receipt(true,true,7,UINT64_MAX));
    puts("S3_N2B0_RECOVERY_MODEL_PASS 2000 corruptions");
}
int main(void){tests();return 0;}
