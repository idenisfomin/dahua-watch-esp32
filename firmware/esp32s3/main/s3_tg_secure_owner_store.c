#include "s3_tg_secure_owner_store.h"

#include "s3_tg_secure_cursor.h"
#include "s3_telegram_delivery.h"

#include "nvs.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define OWNER_PART "guard_sec"
#define OWNER_NAMESPACE "tg_owner"
#define OWNER_KEY "bundle"
#define OWNER_MAGIC UINT32_C(0x4454474F)
#define OWNER_SCHEMA UINT32_C(1)

typedef struct {
    uint32_t magic;
    uint32_t schema;
    s3_tg_boot_record_t record;
} owner_blob_t;

static void wipe(void *v,size_t n)
{
    volatile unsigned char *p=(volatile unsigned char *)v;
    while(n--) *p++=0U;
}
static bool valid_record(const s3_tg_boot_record_t *r)
{
    if (!r || r->provisioning_generation==0U ||
        r->owner_user_id<=0 ||
        r->owner_user_id>S3_TG_BOOT_MAX_OWNER_ID ||
        r->owner_private_chat_id<=0 ||
        r->owner_private_chat_id>S3_TG_BOOT_MAX_OWNER_ID ||
        r->verified_initial_cursor==0U ||
        r->verified_initial_cursor>S3_TG_BOOT_MAX_CURSOR)
        return false;
    const char *end=memchr(r->bot_token,0,sizeof(r->bot_token));
    if (!end || !s3_tg_valid_token(r->bot_token)) return false;

    /* Canonical tail: otherwise raw memcpy could persist leftover RAM
     * beyond the terminator into an encrypted NVS record. */
    const size_t terminated=(size_t)(end-r->bot_token)+1U;
    for(size_t i=terminated;i<sizeof(r->bot_token);++i)
        if(r->bot_token[i]!=0) return false;
    return true;
}
static bool exact_record_equal(const s3_tg_boot_record_t *a,
                                const s3_tg_boot_record_t *b)
{
    if (!a || !b) return false;
    unsigned char diff=0U;
    for(size_t i=0;i<sizeof(a->bot_token);++i)
        diff|=(unsigned char)(a->bot_token[i]^b->bot_token[i]);
    return a->provisioning_generation==b->provisioning_generation &&
           a->owner_user_id==b->owner_user_id &&
           a->owner_private_chat_id==b->owner_private_chat_id &&
           a->verified_initial_cursor==b->verified_initial_cursor &&
           diff==0U;
}

esp_err_t s3_tg_secure_owner_read(s3_tg_boot_record_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    wipe(out,sizeof(*out));
    const esp_err_t gate=s3_tg_secure_cursor_preflight();
    if (gate!=ESP_OK) return gate;

    nvs_handle_t handle=0;
    esp_err_t rc=nvs_open_from_partition(OWNER_PART,OWNER_NAMESPACE,
                                         NVS_READONLY,&handle);
    if (rc!=ESP_OK) return rc;

    owner_blob_t blob={0};
    size_t length=sizeof(blob);
    rc=nvs_get_blob(handle,OWNER_KEY,&blob,&length);
    nvs_close(handle);
    if (rc==ESP_OK) {
        if (length!=sizeof(blob) || blob.magic!=OWNER_MAGIC ||
            blob.schema!=OWNER_SCHEMA || !valid_record(&blob.record))
            rc=ESP_ERR_INVALID_STATE;
        else
            *out=blob.record;
    }
    wipe(&blob,sizeof(blob));
    if (rc!=ESP_OK) wipe(out,sizeof(*out));
    return rc;
}
esp_err_t s3_tg_secure_owner_write_once(const s3_tg_boot_record_t *record)
{
    if (!valid_record(record)) return ESP_ERR_INVALID_ARG;
    const esp_err_t gate=s3_tg_secure_cursor_preflight();
    if (gate!=ESP_OK) return gate;

    nvs_handle_t handle=0;
    esp_err_t rc=nvs_open_from_partition(OWNER_PART,OWNER_NAMESPACE,
                                         NVS_READWRITE,&handle);
    if (rc!=ESP_OK) return rc;

    owner_blob_t blob={0};
    size_t length=sizeof(blob);
    rc=nvs_get_blob(handle,OWNER_KEY,&blob,&length);
    if (rc==ESP_ERR_NVS_NOT_FOUND) {
        wipe(&blob,sizeof(blob));
        blob.magic=OWNER_MAGIC;
        blob.schema=OWNER_SCHEMA;
        blob.record=*record;

        /* Staged bytes contain a secret: never print NVS errors or blob. */
        rc=nvs_set_blob(handle,OWNER_KEY,&blob,sizeof(blob));
        if (rc==ESP_OK) rc=nvs_commit(handle);
    } else if (rc==ESP_OK) {
        rc=ESP_ERR_INVALID_STATE; /* never overwrite even corrupt data */
    }
    nvs_close(handle);
    wipe(&blob,sizeof(blob));
    if (rc!=ESP_OK) return rc;

    /* Verify new handle/readback. Incomplete/ambiguous commit is failure. */
    s3_tg_boot_record_t persisted={0};
    rc=s3_tg_secure_owner_read(&persisted);
    if (rc==ESP_OK && !exact_record_equal(record,&persisted))
        rc=ESP_ERR_INVALID_STATE;
    wipe(&persisted,sizeof(persisted));
    return rc;
}
