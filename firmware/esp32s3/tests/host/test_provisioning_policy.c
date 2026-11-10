#include "s3_provisioning_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static s3_prov_policy_t policy;
static const uint8_t device[16]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
static const uint8_t nonce[16]={16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1};
static const uint8_t proof[]={0x51,0x44,0x31,0x41}; /* non-secret MOCK fixture */

static s3_prov_config_t valid(uint64_t generation)
{
    s3_prov_config_t c={0};
    c.schema_version=S3_PROV_SCHEMA_VERSION;
    c.generation=generation;
    strcpy(c.wifi_secret_ref,"wifi-v1");
    strcpy(c.dahua_secret_ref,"dahua-v1");
    strcpy(c.telegram_secret_ref,"telegram-v1");
    strcpy(c.dahua_host,"recorder.example");
    c.dahua_port=443;
    c.telegram_numeric_chat=-100123;
    c.ca_policy=S3_PROV_CA_POLICY_REQUIRED;
    c.dahua_require_tls=true;
    return c;
}

typedef struct {
    bool auth_ok,write_ok,readback_ok;
    int writes,reads,proof_checks;
    s3_prov_config_t stored;
} mock_t;

static bool verify(void *ctx,const uint8_t *id,const uint8_t *n,
                   uint64_t epoch,const uint8_t *incoming,size_t size)
{
    mock_t *m=ctx;
    ++m->proof_checks;
    return m->auth_ok && memcmp(id,device,sizeof(device))==0 &&
           memcmp(n,nonce,sizeof(nonce))==0 && epoch==1 &&
           size==sizeof(proof) && memcmp(incoming,proof,size)==0;
}
static bool verify_second(void *ctx,const uint8_t *id,const uint8_t *n,
                          uint64_t epoch,const uint8_t *incoming,size_t size)
{
    mock_t *m=ctx;
    return m->auth_ok && memcmp(id,device,sizeof(device))==0 &&
           memcmp(n,nonce,sizeof(nonce))==0 && epoch==2 &&
           size==sizeof(proof) && memcmp(incoming,proof,size)==0;
}
static bool write_store(void *ctx,const s3_prov_config_t *config)
{
    mock_t *m=ctx;
    ++m->writes;
    if(!m->write_ok) return false;
    m->stored=*config;
    return true;
}
static bool read_store(void *ctx,const s3_prov_config_t *config)
{
    mock_t *m=ctx;
    ++m->reads;
    return m->readback_ok && memcmp(&m->stored,config,sizeof(*config))==0;
}

static void test_config(void)
{
    s3_prov_config_t c=valid(1);
    assert(s3_prov_config_valid(&c,0));
    assert(!s3_prov_config_valid(&c,1));
    c.schema_version=2;
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.dahua_require_tls=false;
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.ca_policy=S3_PROV_CA_POLICY_INVALID;
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.dahua_port=0;
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.telegram_numeric_chat=0;
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.telegram_numeric_chat=INT64_C(4503599627370497);
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.telegram_numeric_chat=-INT64_C(4503599627370496);
    assert(s3_prov_config_valid(&c,0));
    c=valid(1);c.generation=UINT64_MAX;
    assert(!s3_prov_config_valid(&c,UINT64_MAX));
    c=valid(1);strcpy(c.dahua_host,"https://recorder.example");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.dahua_host,"user@host.example");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.dahua_host,"a..b");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.dahua_host,"-bad.example");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.dahua_host,"bad-.example");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.wifi_secret_ref,"wifi/../../secret");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.telegram_secret_ref[0]='\0';
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.telegram_secret_ref,"..bad");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.telegram_secret_ref,"bad..");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);strcpy(c.telegram_secret_ref,"bad-");
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);memset(c.telegram_secret_ref,'X',sizeof(c.telegram_secret_ref));
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);memset(c.dahua_host,'X',sizeof(c.dahua_host));
    assert(!s3_prov_config_valid(&c,0));
    c=valid(1);c.generation=3;
    assert(!s3_prov_config_valid(&c,0));
    puts("N1A_CONFIG_STRICT_BOUNDARY_PASS");
}

static void test_happy_path_and_replay(void)
{
    assert(s3_prov_policy_init(&policy,device));
    mock_t m={.auth_ok=true,.write_ok=true,.readback_ok=true};
    s3_prov_config_t config=valid(1);
    assert(!s3_prov_model_committed(&policy));
    assert(!s3_prov_open_maintenance(&policy,false,0,1000));
    assert(!s3_prov_stage(&policy,&config,0));
    assert(s3_prov_open_maintenance(&policy,true,10,1000));
    assert(policy.state==S3_PROV_MAINTENANCE);
    assert(s3_prov_begin_pairing(&policy,1,nonce,12));
    assert(!s3_prov_authorize(&policy,verify,&m,(const uint8_t *)"WRONG",5,13));
    assert(policy.state==S3_PROV_PAIRING);
    assert(s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),14));
    assert(policy.state==S3_PROV_AUTHORIZED);
    assert(s3_prov_stage(&policy,&config,15));
    assert(policy.state==S3_PROV_VALIDATED);
    assert(s3_prov_commit(&policy,write_store,read_store,&m,16));
    assert(policy.state==S3_PROV_ACTIVE);
    assert(policy.committed_generation==1);
    assert(m.writes==1 && m.reads==1);
    assert(s3_prov_model_committed(&policy));
    assert(!s3_prov_commit(&policy,write_store,read_store,&m,17));

    assert(s3_prov_open_maintenance(&policy,true,20,1000));
    assert(!s3_prov_begin_pairing(&policy,1,nonce,21));
    assert(policy.state==S3_PROV_FAULT);

    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,100,1000));
    assert(s3_prov_begin_pairing(&policy,2,nonce,101));
    assert(s3_prov_authorize(&policy,verify_second,&m,proof,sizeof(proof),102));
    config=valid(2);
    assert(!s3_prov_stage(&policy,&config,103)); /* generation must be 1 */
    config=valid(1);
    assert(s3_prov_stage(&policy,&config,104));
    assert(s3_prov_commit(&policy,write_store,read_store,&m,105));
    puts("N1A_SESSION_AUTH_AND_REPLAY_ORACLE_PASS");
}

static void test_fail_closed(void)
{
    uint8_t zero_id[16]={0},zero_nonce[16]={0};
    assert(!s3_prov_policy_init(&policy,zero_id));
    assert(!s3_prov_model_committed(&policy));
    assert(!s3_prov_open_maintenance(&policy,true,0,1000));
    assert(s3_prov_policy_init(&policy,device));
    assert(!s3_prov_open_maintenance(&policy,true,0,0));
    assert(!s3_prov_open_maintenance(&policy,true,0,120001));
    assert(s3_prov_open_maintenance(&policy,true,0,10));
    assert(!s3_prov_begin_pairing(&policy,1,zero_nonce,1));
    assert(policy.state==S3_PROV_FAULT);
    assert(!s3_prov_open_maintenance(&policy,true,2,10));

    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,0,10));
    assert(!s3_prov_begin_pairing(&policy,1,nonce,10));
    assert(policy.state==S3_PROV_DEGRADED);
    assert(!s3_prov_model_committed(&policy));

    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,10,100));
    assert(s3_prov_begin_pairing(&policy,1,nonce,11));
    mock_t m={.auth_ok=false,.write_ok=true,.readback_ok=true};
    for(int i=0;i<3;++i)
        assert(!s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),12+(uint64_t)i));
    assert(policy.state==S3_PROV_FAULT);
    assert(!s3_prov_model_committed(&policy));
    assert(m.proof_checks==3);

    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,500,100));
    assert(s3_prov_begin_pairing(&policy,1,nonce,501));
    assert(!s3_prov_authorize(&policy,NULL,&m,proof,sizeof(proof),502));
    assert(!s3_prov_authorize(&policy,verify,&m,NULL,0,503));
    assert(!s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),504));
    assert(policy.state==S3_PROV_FAULT);

    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,500,100));
    assert(s3_prov_begin_pairing(&policy,1,nonce,501));
    assert(!s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),499));
    assert(policy.state==S3_PROV_FAULT);

    assert(s3_prov_policy_init(&policy,device));
    assert(!s3_prov_open_maintenance(&policy,true,UINT64_MAX-4,10));
    assert(policy.state==S3_PROV_FAULT);
    puts("N1A_TIMEOUT_REPLAY_CLOCK_FAIL_CLOSED_PASS");
}

static void test_secure_store_errors(void)
{
    mock_t m={.auth_ok=true,.write_ok=false,.readback_ok=true};
    s3_prov_config_t cfg=valid(1);
    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,0,1000));
    assert(s3_prov_begin_pairing(&policy,1,nonce,1));
    assert(s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),2));
    assert(s3_prov_stage(&policy,&cfg,3));
    assert(!s3_prov_commit(&policy,write_store,read_store,&m,4));
    assert(m.writes==1 && m.reads==0);
    assert(policy.state==S3_PROV_DEGRADED);
    assert(policy.committed_generation==0);
    assert(!s3_prov_model_committed(&policy));

    m.write_ok=true;m.readback_ok=false;
    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,0,1000));
    assert(s3_prov_begin_pairing(&policy,1,nonce,1));
    assert(s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),2));
    assert(s3_prov_stage(&policy,&cfg,3));
    assert(!s3_prov_commit(&policy,write_store,read_store,&m,4));
    assert(policy.state==S3_PROV_DEGRADED);
    assert(policy.committed_generation==0);
    assert(!s3_prov_model_committed(&policy));

    assert(s3_prov_policy_init(&policy,device));
    assert(s3_prov_open_maintenance(&policy,true,0,1000));
    assert(s3_prov_begin_pairing(&policy,1,nonce,1));
    assert(s3_prov_authorize(&policy,verify,&m,proof,sizeof(proof),2));
    assert(s3_prov_stage(&policy,&cfg,3));
    assert(!s3_prov_commit(&policy,NULL,read_store,&m,4));
    assert(!s3_prov_model_committed(&policy));
    puts("N1A_STORAGE_WRITE_READBACK_FAILURE_PASS");
}

static void deterministic_config_fuzz(void)
{
    uint32_t seed=UINT32_C(0x12345678);
    for(unsigned case_no=0;case_no<4000;++case_no) {
        s3_prov_config_t c=valid(1);
        char *p=case_no%2?c.dahua_host:c.wifi_secret_ref;
        size_t capacity=case_no%2?sizeof(c.dahua_host):sizeof(c.wifi_secret_ref);
        for(size_t i=0;i<capacity;++i) {
            seed=UINT32_C(1664525)*seed+UINT32_C(1013904223);
            p[i]=(char)(seed>>24);
        }
        (void)s3_prov_config_valid(&c,0);
    }
    puts("N1A_BOUNDARY_FUZZ_4000_PASS");
}

int main(void)
{
    assert(!s3_prov_policy_init(NULL,device));
    test_config();
    test_happy_path_and_replay();
    test_fail_closed();
    test_secure_store_errors();
    deterministic_config_fuzz();
    puts("S3_N1A_POLICY_HOST_PASS: MOCK verifier/store only; no secrets/Flash");
    return 0;
}
