#include "s3_tg_secure_cursor.h"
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
    uint32_t magic, schema;
    uint64_t generation,owner,chat,update_id;
} fake_record_t;
_Static_assert(sizeof(fake_record_t)==40U,"NVS record layout changed");

static bool secure_boot_ok=true,flash_ok=true,partition_ok=true;
static bool has_blob=true,read_fail=false,set_fail=false,commit_fail=false;
static bool commit_then_fail=false,readback_bad=false;
static bool release_mode=true;
static bool pending_valid=false;
static unsigned opens=0U,closes=0U,sets=0U,commits=0U;
static fake_record_t stored,staged;
static const s3_tg_cursor_binding_t binding={7U,110001,110001};
static const esp_partition_t found_partition={1};

static bool protected_init=true;
bool s3_n1b1_secure_store_ready(void) { return protected_init; }

bool esp_secure_boot_enabled(void) {return secure_boot_ok;}
bool esp_flash_encryption_enabled(void) {return flash_ok;}
esp_flash_enc_mode_t esp_get_flash_encryption_mode(void)
{
    return release_mode?ESP_FLASH_ENC_MODE_RELEASE:ESP_FLASH_ENC_MODE_DEVELOPMENT;
}
const esp_partition_t *esp_partition_find_first(int type,int subtype,
                                                const char *part)
{
    assert(type==ESP_PARTITION_TYPE_DATA);
    assert(subtype==ESP_PARTITION_SUBTYPE_DATA_NVS);
    assert(strcmp(part,"guard_sec")==0);
    return partition_ok?&found_partition:NULL;
}
esp_err_t nvs_open_from_partition(const char *part,const char *ns,
                                  nvs_open_mode_t mode,nvs_handle_t *handle)
{
    assert(strcmp(part,"guard_sec")==0);
    assert(strcmp(ns,"tg_cursor")==0);
    assert(mode==NVS_READONLY || mode==NVS_READWRITE);
    assert(handle);
    ++opens;
    *handle=(mode==NVS_READWRITE)?2U:1U;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t handle,const char *key,void *out,size_t *bytes)
{
    assert((handle==1U || handle==2U) && !strcmp(key,"state"));
    assert(out && bytes);
    if (read_fail) return ESP_FAIL;
    if (!has_blob) return ESP_ERR_NOT_FOUND;
    assert(*bytes==sizeof(stored));
    const fake_record_t *src=&stored;
    fake_record_t mutated=*src;
    if (readback_bad && commits>0U) {
        --mutated.update_id;
        src=&mutated;
    }
    memcpy(out,src,sizeof(*src));
    *bytes=sizeof(*src);
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t handle,const char *key,
                       const void *value,size_t bytes)
{
    assert(handle==2U && !strcmp(key,"state"));
    assert(value && bytes==sizeof(staged));
    ++sets;
    if (set_fail) return ESP_FAIL;
    memcpy(&staged,value,bytes);
    pending_valid=true;
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t handle)
{
    assert(handle==2U);
    ++commits;
    if (pending_valid && (!commit_fail || commit_then_fail)) {
        stored=staged;
        pending_valid=false;
    }
    return commit_fail?ESP_FAIL:ESP_OK;
}
void nvs_close(nvs_handle_t h)
{
    assert(h==1U || h==2U);
    ++closes;
}
static void reset(void)
{
    secure_boot_ok=true;flash_ok=true;partition_ok=true;release_mode=true;
    read_fail=set_fail=commit_fail=commit_then_fail=readback_bad=false;
    pending_valid=false;has_blob=true;
    opens=closes=sets=commits=0U;
    stored=(fake_record_t){
        .magic=UINT32_C(0x44475443),.schema=1,
        .generation=7,.owner=110001,.chat=110001,.update_id=10
    };
    memset(&staged,0,sizeof(staged));
}
static void fail_closed(void)
{
    uint64_t value=77;
    assert(s3_tg_secure_cursor_read(&binding,&value)!=ESP_OK && value==0);
    assert(s3_tg_secure_cursor_commit(&binding,11)!=ESP_OK);
}

#ifdef TG_TEST_UNSAFE
static void inactive_build(void)
{
    reset();
    assert(s3_tg_secure_cursor_preflight()==ESP_ERR_NOT_SUPPORTED);
    fail_closed();
    assert(opens==0 && sets==0 && commits==0);
    puts("T29_COMPILE_SECURITY_GATES_OFF_NO_NVS_ACCESS_PASS");
}
#else
static void active(void)
{
    reset();
    assert(s3_tg_secure_cursor_preflight()==ESP_OK);
    uint64_t id=0;
    assert(s3_tg_secure_cursor_read(&binding,&id)==ESP_OK && id==10);
    assert(s3_tg_secure_cursor_commit(&binding,11)==ESP_OK);
    assert(stored.update_id==11);
    assert(s3_tg_secure_cursor_read(&binding,&id)==ESP_OK && id==11);
    assert(opens==closes);
    assert(sets==1 && commits==1);
    assert(s3_tg_secure_cursor_commit(&binding,11)==ESP_ERR_INVALID_STATE);
    assert(s3_tg_secure_cursor_commit(&binding,10)==ESP_ERR_INVALID_STATE);
    assert(s3_tg_secure_cursor_commit(&binding,0)==ESP_ERR_INVALID_ARG);
    assert(s3_tg_secure_cursor_commit(&binding,UINT64_MAX)==ESP_ERR_INVALID_ARG);
    puts("T30_MONOTONIC_DURABLE_CALLBACK_READBACK_PASS");
}
static void gates(void)
{
    reset();protected_init=false;fail_closed();assert(opens==0);protected_init=true;
    reset();secure_boot_ok=false;assert(s3_tg_secure_cursor_preflight()==ESP_ERR_INVALID_STATE);
    fail_closed();assert(opens==0);
    reset();flash_ok=false;fail_closed();assert(opens==0);
    reset();release_mode=false;fail_closed();assert(opens==0);
    reset();partition_ok=false;assert(s3_tg_secure_cursor_preflight()==ESP_ERR_NOT_FOUND);
    fail_closed();assert(opens==0);
    reset();has_blob=false;fail_closed();
    reset();stored.magic=0;fail_closed();
    reset();stored.schema=3;fail_closed();
    reset();stored.update_id=0;fail_closed();
    reset();stored.owner=5;fail_closed();
    reset();stored.generation=6;fail_closed();
    reset();stored.chat=4;fail_closed();
    reset();read_fail=true;fail_closed();
    reset();
    const s3_tg_cursor_binding_t other={8,110001,110001};
    uint64_t id=70;
    assert(s3_tg_secure_cursor_read(&other,&id)!=ESP_OK && id==0);
    const s3_tg_cursor_binding_t invalid={0,110001,110001};
    assert(s3_tg_secure_cursor_read(&invalid,&id)==ESP_ERR_INVALID_ARG);
    assert(s3_tg_secure_cursor_read(&binding,NULL)==ESP_ERR_INVALID_ARG);
    puts("T29_T30_RUNTIME_SECURITY_BINDING_MISSING_CORRUPT_PASS");
}
static void storage_failures(void)
{
    reset();set_fail=true;
    assert(s3_tg_secure_cursor_commit(&binding,11)!=ESP_OK);
    assert(stored.update_id==10);
    reset();commit_fail=true;
    assert(s3_tg_secure_cursor_commit(&binding,11)!=ESP_OK);
    assert(stored.update_id==10);
    reset();commit_fail=true;commit_then_fail=true;
    assert(s3_tg_secure_cursor_commit(&binding,11)!=ESP_OK);
    assert(stored.update_id==11); /* ambiguous: success cannot be claimed */
    reset();readback_bad=true;
    assert(s3_tg_secure_cursor_commit(&binding,11)!=ESP_OK);
    assert(stored.update_id==11);
    puts("T30_SET_COMMIT_AMBIGUITY_READBACK_FAULT_PASS");
}
#endif
int main(void)
{
#ifdef TG_TEST_UNSAFE
    inactive_build();
#else
    active();gates();storage_failures();
#endif
    puts("S3_TGCM2_SECURE_CURSOR_HOST_ALL_PASS");
}
