/* Synthetic NVS model: no real Flash, crypto/eFuse, owner proof or Telegram. */
#include "s3_tg_secure_owner_store.h"
#include "s3_tg_secure_cursor.h"
#include "s3_tg_bootstrap_model.h"

#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"
#include "esp_partition.h"
#include "nvs.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    bool present;
    size_t length;
    unsigned char bytes[256];
} kv_t;

static kv_t owner, cursor, owner_stage, cursor_stage, paused, pause_stage;
static bool immediate_set;
static bool secure_boot=true,flash=true,release=true,partition=true;
static bool commit_error=false,commit_even_on_error=false;
static bool set_error=false,read_error=false,corrupt_after_commit=false;
static unsigned opens,sets,commits,closes,reads;
static const esp_partition_t partition_result={1U};
static const s3_tg_cursor_binding_t binding={.provisioning_generation=8,
                                             .owner_user_id=110001,
                                             .owner_private_chat_id=110001};
static s3_tg_boot_record_t config;

static bool protected_init=true;
bool s3_n1b1_secure_store_ready(void) { return protected_init; }

bool esp_secure_boot_enabled(void) {return secure_boot;}
bool esp_flash_encryption_enabled(void) {return flash;}
esp_flash_enc_mode_t esp_get_flash_encryption_mode(void)
{
    return release?ESP_FLASH_ENC_MODE_RELEASE:ESP_FLASH_ENC_MODE_DEVELOPMENT;
}
const esp_partition_t *esp_partition_find_first(int type,int subtype,
                                                 const char *label)
{
    assert(type==ESP_PARTITION_TYPE_DATA);
    assert(subtype==ESP_PARTITION_SUBTYPE_DATA_NVS);
    assert(!strcmp(label,"guard_sec"));
    return partition?&partition_result:NULL;
}
esp_err_t nvs_open_from_partition(const char *part,const char *ns,
                                 nvs_open_mode_t mode,nvs_handle_t *out)
{
    assert(!strcmp(part,"guard_sec"));
    assert(out && (mode==NVS_READONLY || mode==NVS_READWRITE));
    ++opens;
    if(!strcmp(ns,"tg_owner")) *out=(mode==NVS_READONLY)?1U:2U;
    else if(!strcmp(ns,"tg_cursor")) *out=(mode==NVS_READONLY)?3U:4U;
    else if(!strcmp(ns,"tg_pause")) *out=(mode==NVS_READONLY)?5U:6U;
    else assert(0 && "unexpected namespace");
    return ESP_OK;
}
static kv_t *entry(nvs_handle_t h)
{
    if(h==1U || h==2U) return &owner;
    if(h==5U || h==6U) return &paused;
    assert(h==3U || h==4U);return &cursor;
}
static kv_t *pending(nvs_handle_t h)
{
    if(h==2U) return &owner_stage;
    if(h==6U) return &pause_stage;
    assert(h==4U);return &cursor_stage;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,
                       void *out,size_t *length)
{
    assert(out && length);
    assert(!strcmp(key,(h==1U || h==2U)?"bundle":"state"));
    ++reads;
    if(read_error) return ESP_FAIL;
    const kv_t *slot=entry(h);
    if(!slot->present) return ESP_ERR_NVS_NOT_FOUND;
    if(*length<slot->length) return ESP_FAIL;
    memcpy(out,slot->bytes,slot->length);
    *length=slot->length;
    if(corrupt_after_commit && commits>0U)
        ((unsigned char *)out)[0]^=1U;
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,
                       const void *data,size_t length)
{
    assert(h==2U || h==4U || h==6U);
    assert(!strcmp(key,h==2U?"bundle":"state"));
    assert(data && length<=256U);
    ++sets;
    if(set_error && !immediate_set) return ESP_FAIL;
    kv_t *slot=pending(h);
    slot->present=true;
    slot->length=length;
    memcpy(slot->bytes,data,length);
    if(immediate_set) *entry(h)=*slot;
    return set_error?ESP_FAIL:ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h)
{
    assert(h==2U || h==4U || h==6U);
    ++commits;
    if(!commit_error || commit_even_on_error) {
        kv_t *stage=pending(h);
        if(stage->present) *entry(h)=*stage;
        stage->present=false;
    }
    return commit_error?ESP_FAIL:ESP_OK;
}
void nvs_close(nvs_handle_t h)
{
    assert(h>=1 && h<=6);++closes;
}
static void reset(void)
{
    memset(&paused,0,sizeof(paused));
    memset(&pause_stage,0,sizeof(pause_stage));
    immediate_set=false;
    memset(&owner,0,sizeof(owner));
    memset(&cursor,0,sizeof(cursor));
    memset(&owner_stage,0,sizeof(owner_stage));
    memset(&cursor_stage,0,sizeof(cursor_stage));
    memset(&config,0,sizeof(config));
    secure_boot=flash=release=partition=true;
    commit_error=commit_even_on_error=set_error=read_error=false;
    corrupt_after_commit=false;
    opens=sets=commits=closes=reads=0;
    config.provisioning_generation=8;
    config.owner_user_id=110001;
    config.owner_private_chat_id=110001;
    config.verified_initial_cursor=42;
    strcpy(config.bot_token,"12345:FAKE_ONLY");
}
static void assert_no_open(void)
{
    assert(opens==0 && reads==0 && sets==0 && commits==0);
}
#ifdef TG_TEST_UNSAFE
static void inactive(void)
{
    reset();
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_NOT_SUPPORTED);
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_ERR_NOT_SUPPORTED);
    s3_tg_boot_record_t out={0};
    assert(s3_tg_secure_owner_read(&out)==ESP_ERR_NOT_SUPPORTED);
    assert(out.bot_token[0]==0);
    uint64_t seed=100U;
    assert(s3_tg_secure_cursor_read(&binding,&seed)==ESP_ERR_NOT_SUPPORTED);
    assert(seed==0);
    assert_no_open();
    puts("P10_SECURE_CONFIG_OFF_NO_NVS_ACCESS_PASS");
}
#else
static void active(void)
{
    reset();
    assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    s3_tg_boot_record_t saved={0};
    assert(s3_tg_secure_owner_read(&saved)==ESP_OK);
    assert(!strcmp(saved.bot_token,"12345:FAKE_ONLY"));
    assert(saved.provisioning_generation==8);
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_INVALID_STATE);
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_OK);
    uint64_t readback=0;
    assert(s3_tg_secure_cursor_read(&binding,&readback)==ESP_OK && readback==42);
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_ERR_INVALID_STATE);
    assert(s3_tg_secure_cursor_commit(&binding,43)==ESP_OK);
    assert(s3_tg_secure_cursor_read(&binding,&readback)==ESP_OK && readback==43);
    assert(opens==closes);
    memset(&saved,0,sizeof(saved));
    puts("P03_CREDENTIALS_AND_INITIAL_CURSOR_NVS_SIMULATED_PASS");
}
static void fault_gates(void)
{
    reset();protected_init=false;
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_INVALID_STATE);
    assert_no_open();protected_init=true;
    reset();secure_boot=false;
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_INVALID_STATE);
    assert_no_open();
    reset();flash=false;
    assert(s3_tg_secure_owner_write_once(&config)!=ESP_OK);assert_no_open();
    reset();release=false;
    assert(s3_tg_secure_cursor_seed_once(&binding,42)!=ESP_OK);assert_no_open();
    reset();partition=false;
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_NOT_FOUND);
    assert_no_open();
    reset();config.bot_token[0]=0;
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_INVALID_ARG);
    assert_no_open();
    reset();config.bot_token[40]='Z'; /* noncanonical trailing RAM */
    assert(s3_tg_secure_owner_write_once(&config)==ESP_ERR_INVALID_ARG);
    assert_no_open();
    puts("P10_HARDWARE_GATES_FAIL_CLOSED_PASS");
}
static void partial(void)
{
    reset();set_error=true;
    assert(s3_tg_secure_owner_write_once(&config)!=ESP_OK);
    assert(!owner.present);
    reset();commit_error=true;
    assert(s3_tg_secure_owner_write_once(&config)!=ESP_OK);
    assert(!owner.present);
    reset();commit_error=commit_even_on_error=true;
    assert(s3_tg_secure_owner_write_once(&config)!=ESP_OK);
    assert(owner.present); /* ambiguous write -> failure anyway */
    reset();corrupt_after_commit=true;
    assert(s3_tg_secure_owner_write_once(&config)!=ESP_OK);
    assert(owner.present);
    reset();assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    owner.bytes[0]^=1U;
    s3_tg_boot_record_t wrong={0};
    assert(s3_tg_secure_owner_read(&wrong)!=ESP_OK);
    assert(wrong.bot_token[0]==0);
    reset();assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    config.provisioning_generation=9;
    assert(s3_tg_secure_owner_write_once(&config)!=ESP_OK);
    reset();assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_OK);
    cursor.bytes[0]^=1U;
    assert(s3_tg_secure_cursor_seed_once(&binding,42)!=ESP_OK);
    puts("P04_P05_P06_CREDENTIAL_CORRUPTION_NVS_AMBIGUITY_PASS");
}
#endif
int main(void)
{
#ifdef TG_TEST_UNSAFE
    inactive();
#else
    active();fault_gates();partial();
#endif
    puts("S3_TGCM3_PROTECTED_STORAGE_HOST_ALL_PASS");
    return 0;
}
