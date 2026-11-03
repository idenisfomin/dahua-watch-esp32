#include "s3_n2b2_tx.h"
#include <openssl/evp.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* TEST_FAKE keys and ports. Never use in firmware or real storage. */
static uint8_t fake_key[32];
static s3_n2b2_workspace_t work;
static s3_account_monitor_t proposed;
static s3_n2b2_model_t model;
static s3_n2b2_identity_t ident;
static s3_n2b2_crypto_t crypto;

static bool openssl_seal(void *opaque,const uint8_t nonce[12],
    const uint8_t *aad,size_t aad_len,const uint8_t *plain,size_t n,
    uint8_t *cipher,uint8_t tag[16])
{
    const unsigned char *key=(const unsigned char *)opaque;
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();
    if (!c) return false;
    int len=0, total=0;
    int ok=EVP_EncryptInit_ex(c,EVP_aes_256_gcm(),NULL,NULL,NULL)==1 &&
        EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_IVLEN,12,NULL)==1 &&
        EVP_EncryptInit_ex(c,NULL,NULL,key,nonce)==1 &&
        EVP_EncryptUpdate(c,NULL,&len,aad,(int)aad_len)==1 &&
        EVP_EncryptUpdate(c,cipher,&len,plain,(int)n)==1;
    total=len;
    if (ok) ok=EVP_EncryptFinal_ex(c,cipher+total,&len)==1 &&
               EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
    EVP_CIPHER_CTX_free(c);
    return ok!=0;
}
static bool openssl_open(void *opaque,const uint8_t nonce[12],
    const uint8_t *aad,size_t aad_len,const uint8_t *cipher,size_t n,
    const uint8_t tag[16],uint8_t *plain)
{
    const unsigned char *key=(const unsigned char *)opaque;
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();
    if (!c) return false;
    int len=0, total=0;
    int ok=EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),NULL,NULL,NULL)==1 &&
        EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_IVLEN,12,NULL)==1 &&
        EVP_DecryptInit_ex(c,NULL,NULL,key,nonce)==1 &&
        EVP_DecryptUpdate(c,NULL,&len,aad,(int)aad_len)==1 &&
        EVP_DecryptUpdate(c,plain,&len,cipher,(int)n)==1;
    total=len;
    if (ok) {
        ok=EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,(void *)tag)==1 &&
           EVP_DecryptFinal_ex(c,plain+total,&len)==1;
    }
    EVP_CIPHER_CTX_free(c);
    if (!ok) s3_n2b2_wipe(plain,n);
    return ok!=0;
}

static void kat(void)
{
    /* Public BoringSSL AES-256-GCM zero key, zero IV, zero 16B PT. */
    const uint8_t ct_expected[16]={
        0xce,0xa7,0x40,0x3d,0x4d,0x60,0x6b,0x6e,
        0x07,0x4e,0xc5,0xd3,0xba,0xf3,0x9d,0x18
    };
    const uint8_t tag_expected[16]={
        0xd0,0xd1,0xc8,0xa7,0x99,0x99,0x6b,0xf0,
        0x26,0x5b,0x98,0xb5,0xd4,0x8a,0xb9,0x19
    };
    uint8_t iv[12]={0}, pt[16]={0}, ct[16]={0},tag[16]={0},result[16]={0};
    assert(openssl_seal(fake_key,iv,(const uint8_t *)"",0,pt,16,ct,tag));
    assert(memcmp(ct,ct_expected,16)==0 && memcmp(tag,tag_expected,16)==0);
    assert(openssl_open(fake_key,iv,(const uint8_t *)"",0,ct,16,tag,result));
    assert(memcmp(result,pt,16)==0);
    tag[0]^=1;
    memset(result,0xA5,sizeof(result));
    assert(!openssl_open(fake_key,iv,(const uint8_t *)"",0,ct,16,tag,result));
    for (size_t j=0;j<sizeof(result);++j) assert(result[j]==0);
    puts("N2B2_C01_C02_AES256_GCM_KAT_PASS");
}

typedef enum {
    F_NONE=0,F_ERASE,F_NONCE_1,F_NONCE_2,
    F_RECORD_WRITE,F_RECORD_READ,F_MARKER_WRITE,F_MARKER_READ,
    F_FLOOR_BEFORE,F_FLOOR_AFTER
} fault_t;

typedef struct {
    struct {
        uint8_t record[S3_N2B2_MAX_ENVELOPE];
        size_t record_len;
        uint8_t marker[S3_N2B2_MARKER_MAX];
        size_t marker_len;
    } slot[2];
    uint64_t floor;
    uint64_t nonce;
    unsigned nonces_for_tx;
    bool did_record_write;
    bool did_marker_write;
    fault_t fault;
    bool apply_then_fail;
    bool repeat_second_nonce;
    unsigned erases;
} fake_store_t;
static fake_store_t st, snapshot;
static s3_n2b2_store_port_t port;

static s3_n2b2_io_t fake_read(void *opaque,unsigned slot,unsigned kind,
                             uint8_t *dst,size_t cap,size_t *out_len)
{
    fake_store_t *s=(fake_store_t *)opaque;
    assert(slot<2U && (kind==1U || kind==2U));
    if (out_len) *out_len=0;
    if ((s->fault==F_RECORD_READ && kind==1U && s->did_record_write) ||
        (s->fault==F_MARKER_READ && kind==2U && s->did_marker_write))
        return S3_N2B2_IO_FAILURE;
    const uint8_t *src=kind==1U ? s->slot[slot].record:s->slot[slot].marker;
    const size_t len=kind==1U ? s->slot[slot].record_len:s->slot[slot].marker_len;
    if (!len) return S3_N2B2_IO_MISSING;
    if (len>cap || !out_len) return S3_N2B2_IO_FAILURE;
    memcpy(dst,src,len);
    *out_len=len;
    return S3_N2B2_IO_OK;
}
static s3_n2b2_io_t fake_write(void *opaque,unsigned slot,unsigned kind,
                              const uint8_t *src,size_t length)
{
    fake_store_t *s=(fake_store_t *)opaque;
    assert(slot<2U && (kind==1U || kind==2U));
    const bool failing=(kind==1U && s->fault==F_RECORD_WRITE) ||
                       (kind==2U && s->fault==F_MARKER_WRITE);
    if (failing && !s->apply_then_fail) return S3_N2B2_IO_FAILURE;
    assert(length <= (kind==1U ? sizeof(s->slot[slot].record)
                             : sizeof(s->slot[slot].marker)));
    if (kind==1U) {
        memcpy(s->slot[slot].record,src,length);
        s->slot[slot].record_len=length;
        s->did_record_write=true;
    } else {
        memcpy(s->slot[slot].marker,src,length);
        s->slot[slot].marker_len=length;
        s->did_marker_write=true;
    }
    return failing ? S3_N2B2_IO_AMBIGUOUS : S3_N2B2_IO_OK;
}
static s3_n2b2_io_t fake_erase_marker(void *opaque,unsigned slot)
{
    fake_store_t *s=(fake_store_t *)opaque;
    assert(slot<2U);
    s->erases++;
    if (s->fault==F_ERASE && !s->apply_then_fail)
        return S3_N2B2_IO_FAILURE;
    s->slot[slot].marker_len=0;
    return s->fault==F_ERASE ? S3_N2B2_IO_AMBIGUOUS : S3_N2B2_IO_OK;
}
static s3_n2b2_io_t fake_nonce(void *opaque,uint8_t nonce[12])
{
    fake_store_t *s=(fake_store_t *)opaque;
    s->nonces_for_tx++;
    if ((s->fault==F_NONCE_1 && s->nonces_for_tx==1U) ||
        (s->fault==F_NONCE_2 && s->nonces_for_tx==2U))
        return S3_N2B2_IO_FAILURE;
    if (s->nonce==UINT64_MAX) return S3_N2B2_IO_FAILURE;
    if (!(s->repeat_second_nonce && s->nonces_for_tx==2U))
        s->nonce++;
    memset(nonce,0,12);
    for (unsigned k=0;k<8U;k++)nonce[k]=(uint8_t)(s->nonce>>(8U*k));
    return S3_N2B2_IO_OK;
}
static s3_n2b2_io_t fake_floor(void *opaque,uint64_t *g)
{
    const fake_store_t *s=(const fake_store_t *)opaque;
    *g=s->floor;
    return S3_N2B2_IO_OK;
}
static s3_n2b2_io_t fake_advance(void *opaque,uint64_t old,uint64_t gen)
{
    fake_store_t *s=(fake_store_t *)opaque;
    if (s->floor!=old || gen!=old+1U) return S3_N2B2_IO_FAILURE;
    if (s->fault==F_FLOOR_BEFORE) return S3_N2B2_IO_FAILURE;
    s->floor=gen;
    return s->fault==F_FLOOR_AFTER ? S3_N2B2_IO_AMBIGUOUS : S3_N2B2_IO_OK;
}
static void boot_model(bool fresh)
{
    memset(&work,0,sizeof(work));
    assert(s3_n2b2_model_init(&model,&ident,&crypto,&port,&work,fresh));
    assert(!s3_n2b2_model_production_admitted(&model));
}
static void setup(void)
{
    memset(&st,0,sizeof(st));
    memset(&ident,0,sizeof(ident));
    ident.owner_epoch=9;
    ident.key_id=7;
    ident.device_id[0]=1;
    ident.owner_id[0]=2;
    ident.verified_external_identity=true;
    crypto=(s3_n2b2_crypto_t){openssl_seal,openssl_open,fake_key};
    port=(s3_n2b2_store_port_t){
        fake_read,fake_write,fake_erase_marker,fake_nonce,
        fake_floor,fake_advance,&st
    };
    s3_account_monitor_init(&proposed);
    users_snapshot_t s={0};
    s.count=1;s.validated_complete=1;
    strcpy(s.users[0].name,"admin");
    strcpy(s.users[0].group,"admin");
    assert(s3_account_monitor_approve_baseline(&proposed,&s,true));
    boot_model(true);
}
static void stage_pending(void)
{
    users_snapshot_t s=proposed.baseline;
    s.count=2;
    strcpy(s.users[1].name,"observer");
    strcpy(s.users[1].group,"user");
    assert(s3_account_monitor_observe(&proposed,&s)==S3_MONITOR_STAGED);
    assert(proposed.pending_count==1);
}
static s3_n2b2_position_t first_commit(void)
{
    s3_n2b2_position_t init={0},one={0};
    assert(s3_n2b2_model_recover(&model,&init)==S3_N2B2_MODEL_EMPTY);
    assert(s3_n2b2_model_commit(&model,&proposed,&init,&one)
           ==S3_N2B2_MODEL_COMMITTED);
    assert(one.valid && one.generation==1U && one.slot==0U);
    assert(st.floor==1U && !s3_n2b2_model_production_admitted(&model));
    return one;
}
static void crypto_metadata_tests(void)
{
    setup();
    s3_n2b2_position_t one=first_commit();
    const size_t sz=st.slot[one.slot].record_len;
    assert(sz>S3_N2B2_HEAD+S3_N2B2_TAG);
    uint8_t image[S3_N2B2_MAX_ENVELOPE];
    memcpy(image,st.slot[one.slot].record,sz);
    size_t len=0;
    uint64_t gen=0;
    assert(s3_n2b2_open(&ident,&crypto,0,1,image,sz,work.plaintext,
           sizeof(work.plaintext),&len,&gen)==S3_N2B2_ENV_OK && gen==1U);
    assert(s3_n2b1_decode(work.plaintext,len,9,1,&work.decoded));
    assert(work.decoded.baseline.count==1U);
    /* AAD: every header byte is authenticated or rejected by shape/binding. */
    for (size_t i=0;i<S3_N2B2_HEAD;++i) {
        image[i]^=1U;
        memset(work.plaintext,0xA5,sizeof(work.plaintext));
        assert(s3_n2b2_open(&ident,&crypto,0,1,image,sz,work.plaintext,
               sizeof(work.plaintext),&len,&gen)!=S3_N2B2_ENV_OK);
        assert(len==0 && gen==0);
        for (unsigned j=0;j<20U;++j) assert(work.plaintext[j]==0);
        image[i]^=1U;
    }
    image[S3_N2B2_HEAD]^=1U;
    assert(s3_n2b2_open(&ident,&crypto,0,1,image,sz,work.plaintext,
           sizeof(work.plaintext),&len,&gen)!=S3_N2B2_ENV_OK);
    image[S3_N2B2_HEAD]^=1U;
    image[sz-1U]^=1U;
    assert(s3_n2b2_open(&ident,&crypto,0,1,image,sz,work.plaintext,
           sizeof(work.plaintext),&len,&gen)!=S3_N2B2_ENV_OK);
    image[sz-1U]^=1U;
    assert(s3_n2b2_open(&ident,&crypto,1,1,image,sz,work.plaintext,
           sizeof(work.plaintext),&len,&gen)!=S3_N2B2_ENV_OK);
    assert(s3_n2b2_open(&ident,&crypto,0,1,image,sz-1U,work.plaintext,
           sizeof(work.plaintext),&len,&gen)!=S3_N2B2_ENV_OK);
    ident.owner_id[0]^=1U;
    assert(s3_n2b2_open(&ident,&crypto,0,1,image,sz,work.plaintext,
           sizeof(work.plaintext),&len,&gen)!=S3_N2B2_ENV_OK);
    ident.owner_id[0]^=1U;
    puts("N2B2_C03_C04_C05_C06_C07_AUTH_HEADER_PASS");
}
static void crash_injection(void)
{
    setup();
    s3_n2b2_position_t one=first_commit(), two={0};
    stage_pending();
    st.nonces_for_tx=0;
    snapshot=st;
    /* Historical writes are not part of the NEW transaction fault window. */
    snapshot.did_record_write=false;
    snapshot.did_marker_write=false;
    const struct {
        fault_t fault;
        bool apply;
        s3_n2b2_model_result_t recovery;
        uint64_t expected_gen;
    } cases[] = {
        {F_ERASE,false,S3_N2B2_MODEL_RECOVERED,1},
        {F_ERASE,true,S3_N2B2_MODEL_RECOVERED,1},
        {F_NONCE_1,false,S3_N2B2_MODEL_RECOVERED,1},
        {F_NONCE_2,false,S3_N2B2_MODEL_RECOVERED,1},
        {F_RECORD_WRITE,false,S3_N2B2_MODEL_RECOVERED,1},
        {F_RECORD_WRITE,true,S3_N2B2_MODEL_RECOVERED,1},
        {F_RECORD_READ,false,S3_N2B2_MODEL_RECOVERED,1},
        {F_MARKER_WRITE,false,S3_N2B2_MODEL_RECOVERED,1},
        {F_MARKER_WRITE,true,S3_N2B2_MODEL_BLOCKED,0},
        {F_MARKER_READ,false,S3_N2B2_MODEL_BLOCKED,0},
        {F_FLOOR_BEFORE,false,S3_N2B2_MODEL_BLOCKED,0},
        {F_FLOOR_AFTER,true,S3_N2B2_MODEL_RECOVERED,2}
    };
    for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        st=snapshot; st.fault=cases[i].fault;
        st.apply_then_fail=cases[i].apply;
        st.nonces_for_tx=0;
        boot_model(true);
        assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
               ==S3_N2B2_MODEL_BLOCKED);
        assert(!two.valid);
        assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
               ==S3_N2B2_MODEL_BLOCKED); /* sticky */
        st.fault=F_NONE; st.did_record_write=false; st.did_marker_write=false;
        boot_model(true); /* simulated reboot, same fake Flash and floor */
        s3_n2b2_position_t p={0};
        s3_n2b2_model_result_t got=s3_n2b2_model_recover(&model,&p);
        if (got!=cases[i].recovery)
            fprintf(stderr,"N2B2_DEBUG case=%zu fault=%d apply=%d wanted=%d got=%d floor=%llu r0=%zu m0=%zu r1=%zu m1=%zu\n",
                    i,(int)cases[i].fault,(int)cases[i].apply,
                    (int)cases[i].recovery,(int)got,
                    (unsigned long long)st.floor,
                    st.slot[0].record_len,st.slot[0].marker_len,
                    st.slot[1].record_len,st.slot[1].marker_len);
        assert(got==cases[i].recovery);
        if (cases[i].recovery==S3_N2B2_MODEL_RECOVERED) {
            assert(p.generation==cases[i].expected_gen);
            assert(work.recovered.approved);
        } else assert(!p.valid);
    }
    puts("N2B2_C10_C11_C12_C13_C14_C15_C16_C17_C23_FAULTS_PASS");
}
static void generation_replay_tests(void)
{
    setup();
    s3_n2b2_position_t one=first_commit(),two={0};
    stage_pending();
    snapshot=st;
    assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
           ==S3_N2B2_MODEL_COMMITTED);
    assert(two.valid && two.generation==2U && two.slot==1U);
    boot_model(false);
    s3_n2b2_position_t recovered={0};
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_RECOVERED);
    assert(work.recovered.pending_count==1U);
    assert(work.recovered.pending_head==0U);
    assert(st.floor==2U);
    /* Replay only flash, keep independent fake floor 2. */
    fake_store_t state2=st;
    st.slot[0]=snapshot.slot[0];
    st.slot[1]=snapshot.slot[1];
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_BLOCKED);
    /* Replay whole fake floor too would pass: documented lack of trust. */
    st=snapshot;
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_RECOVERED);
    st=state2;
    /* Both slots duplicate generation via copying bytes yields slot mismatch. */
    st.slot[1]=st.slot[0];
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_BLOCKED);
    /* Floor ahead with marker absent cannot be repaired silently. */
    st=state2; st.slot[1].marker_len=0;
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_BLOCKED);
    /* Copy of ciphertext to another device/owner fails binding. */
    st=state2;
    ident.device_id[0]^=2U;
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_BLOCKED);
    ident.device_id[0]^=2U;
    /* Third transaction overwrites the old slot and must leave G=2 valid. */
    st=state2;boot_model(false);
    s3_account_monitor_t third=proposed;
    assert(s3_account_monitor_ack(&third,third.pending[0].token,true));
    s3_n2b2_position_t three={0};
    assert(s3_n2b2_model_commit(&model,&third,&two,&three)
           ==S3_N2B2_MODEL_COMMITTED);
    assert(three.generation==3U && three.slot==0U);
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_RECOVERED);
    assert(work.recovered.pending_count==0U);
    puts("N2B2_C18_C19_C20_C21_C22_ROLLBACK_AND_WRAP_PASS");
}
static void old_marker_powercut(void)
{
    setup();
    s3_n2b2_position_t one=first_commit(),two={0},three={0};
    stage_pending();
    assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
           ==S3_N2B2_MODEL_COMMITTED);
    st.fault=F_RECORD_WRITE;
    st.apply_then_fail=true;
    st.nonces_for_tx=0;
    assert(s3_n2b2_model_commit(&model,&proposed,&two,&three)
           ==S3_N2B2_MODEL_BLOCKED);
    st.fault=F_NONE;st.did_record_write=false;st.did_marker_write=false;
    boot_model(false);
    s3_n2b2_position_t recovered={0};
    assert(s3_n2b2_model_recover(&model,&recovered)==S3_N2B2_MODEL_RECOVERED);
    assert(recovered.generation==2U && work.recovered.pending_count==1U);
    /* Crash just after clearing the old marker on the alternate slot,
     * before writing the new candidate; committed G=2 must survive. */
    setup();one=first_commit();stage_pending();
    assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
           ==S3_N2B2_MODEL_COMMITTED);
    st.fault=F_ERASE;st.apply_then_fail=true;st.nonces_for_tx=0;
    assert(s3_n2b2_model_commit(&model,&proposed,&two,&three)
           ==S3_N2B2_MODEL_BLOCKED);
    assert(st.slot[0].marker_len==0U);
    st.fault=F_NONE;boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)
           ==S3_N2B2_MODEL_RECOVERED);
    assert(recovered.generation==2U && work.recovered.pending_count==1U);
    puts("N2B2_C11_THIRD_SLOT_CRASH_PASS");
}
static void nonce_and_preflight_matrix(void)
{
    s3_n2b2_position_t one={0},two={0},recovered={0};
    setup();
    one=first_commit();stage_pending();
    st.nonces_for_tx=0;
    st.repeat_second_nonce=true;
    assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
           ==S3_N2B2_MODEL_BLOCKED);
    assert(st.floor==1U && st.slot[1].marker_len==0U);
    st.repeat_second_nonce=false;
    boot_model(false);
    assert(s3_n2b2_model_recover(&model,&recovered)
           ==S3_N2B2_MODEL_RECOVERED && recovered.generation==1U);

    setup();one=first_commit();stage_pending();
    st.nonces_for_tx=0;st.nonce=UINT64_MAX;
    assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
           ==S3_N2B2_MODEL_BLOCKED);
    assert(st.floor==1U && st.slot[1].record_len==0U);

    /* Invalid candidate must not erase prior committed alternate marker. */
    setup();one=first_commit();stage_pending();
    const unsigned erases=st.erases;
    proposed.pending_head=proposed.pending_count; /* invalid N2B1 */
    assert(s3_n2b2_model_commit(&model,&proposed,&one,&two)
           ==S3_N2B2_MODEL_BLOCKED);
    assert(st.erases==erases && st.floor==1U);

    /* Zero or overflowing generation is forbidden before encryption. */
    setup();
    static uint8_t plain[S3_N2B1_HEADER_BYTES]={0};
    static uint8_t envelope[S3_N2B2_MAX_ENVELOPE];
    uint8_t nonce[12]={1U};
    size_t bytes=123U;
    assert(s3_n2b2_seal(&ident,&crypto,0U,S3_N2B2_CHECKPOINT,0U,
                        nonce,plain,sizeof(plain),envelope,sizeof(envelope),
                        &bytes)==S3_N2B2_ENV_INVALID && bytes==0U);
    assert(s3_n2b2_seal(&ident,&crypto,0U,S3_N2B2_CHECKPOINT,UINT64_MAX,
                        nonce,plain,sizeof(plain),envelope,sizeof(envelope),
                        &bytes)==S3_N2B2_ENV_INVALID && bytes==0U);
    /* No identity proof/key context cannot authorize even model startup. */
    setup();
    ident.verified_external_identity=false;
    assert(!s3_n2b2_model_init(&model,&ident,&crypto,&port,&work,false));
    ident.verified_external_identity=true;
    ident.device_id[0]=0U;
    assert(!s3_n2b2_model_init(&model,&ident,&crypto,&port,&work,false));
    ident.device_id[0]=1U;
    s3_n2b2_crypto_t invalid_crypto=crypto;
    invalid_crypto.open=NULL;
    assert(!s3_n2b2_model_init(&model,&ident,&invalid_crypto,&port,&work,false));
    puts("N2B2_C08_C09_C22_NONCE_INVALID_IO_GATES_PASS");
}

static void authenticated_malformed_checkpoint(void)
{
    setup();
    static uint8_t bad_payload[S3_N2B1_MAX_BYTES];
    static uint8_t sealed[S3_N2B2_MAX_ENVELOPE];
    static uint8_t decrypted[S3_N2B1_MAX_BYTES];
    size_t len=0,bytes=0,got=0;
    uint64_t gen=0;
    uint8_t nonce[12]={1U};
    assert(s3_n2b1_encode(&proposed,ident.owner_epoch,1U,bad_payload,
                          sizeof(bad_payload),&len));
    bad_payload[0]^=1U; /* authenticated but semantically invalid V1 */
    assert(s3_n2b2_seal(&ident,&crypto,0U,S3_N2B2_CHECKPOINT,1U,
                        nonce,bad_payload,len,sealed,sizeof(sealed),&bytes)
           ==S3_N2B2_ENV_OK);
    assert(s3_n2b2_open(&ident,&crypto,0U,S3_N2B2_CHECKPOINT,
                        sealed,bytes,decrypted,sizeof(decrypted),&got,&gen)
           ==S3_N2B2_ENV_OK);
    assert(gen==1U && got==len &&
           !s3_n2b1_decode(decrypted,got,ident.owner_epoch,gen,
                            &work.decoded));
    /* Maximum size + buffer cap, authenticated envelope is 27,912 bytes. */
    memset(bad_payload,0,sizeof(bad_payload));
    nonce[0]=2U;
    assert(s3_n2b2_seal(&ident,&crypto,0U,S3_N2B2_CHECKPOINT,1U,
                        nonce,bad_payload,sizeof(bad_payload),
                        sealed,sizeof(sealed),&bytes)==S3_N2B2_ENV_OK);
    assert(bytes==S3_N2B2_MAX_ENVELOPE);
    assert(s3_n2b2_open(&ident,&crypto,0U,S3_N2B2_CHECKPOINT,
                        sealed,bytes,decrypted,sizeof(decrypted),&got,&gen)
           ==S3_N2B2_ENV_OK);
    assert(got==sizeof(bad_payload));
    assert(!s3_n2b1_decode(decrypted,got,ident.owner_epoch,gen,
                           &work.decoded));
    puts("N2B2_C02_C06_AUTHENTICATED_MALFORMED_V1_AND_MAX_BOUND_PASS");
}
static void corruption_matrix(void)
{
    setup();
    (void)first_commit();
    const size_t n=st.slot[0].record_len;
    uint8_t original[S3_N2B2_MAX_ENVELOPE];
    memcpy(original,st.slot[0].record,n);
    for (unsigned j=0;j<10000U;j++) {
        memcpy(st.slot[0].record,original,n);
        const size_t index=((uint32_t)j*217U)%n;
        st.slot[0].record[index]^=(uint8_t)(1U << (j%8U));
        boot_model(false);
        s3_n2b2_position_t p={0};
        assert(s3_n2b2_model_recover(&model,&p)==S3_N2B2_MODEL_BLOCKED);
        assert(!p.valid && !s3_n2b2_model_production_admitted(&model));
    }
    puts("N2B2_C24_10000_MUTATIONS_PASS");
}
int main(void)
{
    printf("N2B2_HOST_WORKSPACE_BYTES %zu MONITOR_BYTES %zu\n",
           sizeof(work),sizeof(proposed));
    kat();
    crypto_metadata_tests();
    crash_injection();
    generation_replay_tests();
    old_marker_powercut();
    nonce_and_preflight_matrix();
    authenticated_malformed_checkpoint();
    corruption_matrix();
    return 0;
}
