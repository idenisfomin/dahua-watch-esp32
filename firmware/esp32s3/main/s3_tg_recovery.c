#include "s3_tg_recovery.h"
#include "s3_tg_secure_owner_store.h"
#include "nvs.h"
#include <string.h>
typedef struct {
    uint32_t magic,schema;
    uint64_t generation,user,chat,stopped;
} pause_record_t;
static void wipe(void *v,size_t n) {
    volatile unsigned char *p=v;while(n--) *p++=0;
}
static bool binding_ok(const s3_tg_cursor_binding_t *b) {
    return b && b->provisioning_generation && b->owner_user_id>0 &&
        b->owner_private_chat_id>0 &&
        b->owner_user_id<=S3_TG_BOOT_MAX_OWNER_ID &&
        b->owner_private_chat_id<=S3_TG_BOOT_MAX_OWNER_ID;
}
static bool matches(const pause_record_t *r,const s3_tg_cursor_binding_t *b) {
    return r->magic==UINT32_C(0x34504754) && r->schema==1 &&
        r->generation==b->provisioning_generation &&
        r->user==(uint64_t)b->owner_user_id &&
        r->chat==(uint64_t)b->owner_private_chat_id && r->stopped==1;
}
esp_err_t s3_tg_pause_read(const s3_tg_cursor_binding_t *b) {
    if(!binding_ok(b)) return ESP_ERR_INVALID_ARG;
    esp_err_t rc=s3_tg_secure_cursor_preflight();
    if(rc!=ESP_OK) return rc;
    nvs_handle_t h=0;
    rc=nvs_open_from_partition("guard_sec","tg_pause",NVS_READONLY,&h);
    if(rc!=ESP_OK) return rc;
    pause_record_t r={0};size_t n=sizeof(r);
    rc=nvs_get_blob(h,"state",&r,&n);nvs_close(h);
    if(rc==ESP_OK && (n!=sizeof(r) || !matches(&r,b)))
        rc=ESP_ERR_INVALID_STATE;
    wipe(&r,sizeof(r));return rc;
}
esp_err_t s3_tg_pause_save(const s3_tg_cursor_binding_t *b) {
    if(!binding_ok(b)) return ESP_ERR_INVALID_ARG;
    esp_err_t rc=s3_tg_secure_cursor_preflight();
    if(rc!=ESP_OK) return rc;
    nvs_handle_t h=0;
    rc=nvs_open_from_partition("guard_sec","tg_pause",NVS_READWRITE,&h);
    if(rc!=ESP_OK) return rc;
    pause_record_t r={0};size_t n=sizeof(r);
    rc=nvs_get_blob(h,"state",&r,&n);
    if(rc==ESP_OK) {
        rc=(n==sizeof(r) && matches(&r,b))?ESP_OK:ESP_ERR_INVALID_STATE;
    } else if(rc==ESP_ERR_NVS_NOT_FOUND) {
        r=(pause_record_t){UINT32_C(0x34504754),1,
            b->provisioning_generation,(uint64_t)b->owner_user_id,
            (uint64_t)b->owner_private_chat_id,1};
        rc=nvs_set_blob(h,"state",&r,sizeof(r));
        if(rc==ESP_OK) rc=nvs_commit(h);
    }
    nvs_close(h);wipe(&r,sizeof(r));
    if(rc!=ESP_OK) return rc;
    return s3_tg_pause_read(b);
}
esp_err_t s3_tg_recover(const s3_tg_cursor_binding_t *b,s3_tg_recovered_t *out) {
    if(!out) return ESP_ERR_INVALID_ARG;
    wipe(out,sizeof(*out));out->stopped=true;
    if(!binding_ok(b)) return ESP_ERR_INVALID_ARG;
    esp_err_t rc=s3_tg_secure_cursor_preflight();
    if(rc!=ESP_OK) return rc;
    s3_tg_boot_record_t r={0};uint64_t cursor=0;
    rc=s3_tg_secure_owner_read(&r);
    if(rc==ESP_OK &&
       (r.provisioning_generation!=b->provisioning_generation ||
        r.owner_user_id!=b->owner_user_id ||
        r.owner_private_chat_id!=b->owner_private_chat_id))
        rc=ESP_ERR_INVALID_STATE;
    if(rc==ESP_OK) rc=s3_tg_secure_cursor_read(b,&cursor);
    if(rc==ESP_OK && cursor<r.verified_initial_cursor) rc=ESP_ERR_INVALID_STATE;
    if(rc==ESP_OK) rc=s3_tg_pause_read(b);
    /* Recheck before exposing secret; single owner excludes concurrent storage changes. */
    if(rc==ESP_OK) rc=s3_tg_secure_cursor_preflight();
    if(rc==ESP_OK) {out->owner=r;out->cursor=cursor;}
    wipe(&r,sizeof(r));return rc;
}
