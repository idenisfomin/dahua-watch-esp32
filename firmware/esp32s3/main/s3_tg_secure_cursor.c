#include "s3_tg_secure_cursor.h"

#include "sdkconfig.h"
#include "s3_n1b1_secure_storage.h"
#include <stdbool.h>
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"
#include "esp_partition.h"
#include "nvs.h"

/* No partition initialization, key generation or destructive operations.
 * Never fall back to unencrypted default nvs. */
#define TG2_CURSOR_PART "guard_sec"
#define TG2_CURSOR_NAMESPACE "tg_cursor"
#define TG2_CURSOR_KEY "state"
#define TG2_CURSOR_MAGIC UINT32_C(0x44475443)
#define TG2_CURSOR_SCHEMA UINT32_C(1)
#define TG2_CURSOR_MAX_ID UINT64_C(9007199254740990)

typedef struct {
    uint32_t magic;
    uint32_t schema;
    uint64_t provisioning_generation;
    uint64_t owner_user_id;
    uint64_t owner_private_chat_id;
    uint64_t update_id;
} cursor_record_t;

static bool valid_binding(const s3_tg_cursor_binding_t *binding)
{
    return binding && binding->provisioning_generation>0U &&
           binding->owner_user_id>0 &&
           binding->owner_private_chat_id>0 &&
           (uint64_t)binding->owner_user_id<=UINT64_C(4503599627370495) &&
           (uint64_t)binding->owner_private_chat_id<=UINT64_C(4503599627370495);
}
static bool valid_record(const cursor_record_t *r,
                         const s3_tg_cursor_binding_t *binding)
{
    return r && valid_binding(binding) &&
           r->magic==TG2_CURSOR_MAGIC &&
           r->schema==TG2_CURSOR_SCHEMA &&
           r->provisioning_generation==binding->provisioning_generation &&
           r->owner_user_id==(uint64_t)binding->owner_user_id &&
           r->owner_private_chat_id==(uint64_t)binding->owner_private_chat_id &&
           r->update_id>0U && r->update_id<=TG2_CURSOR_MAX_ID;
}

/* No checks can establish a trusted physical root of trust solely by
 * observing flags/SDK APIs. This gate is a necessary, not sufficient, check.
 */
esp_err_t s3_tg_secure_cursor_preflight(void)
{
#if !defined(CONFIG_SECURE_BOOT_V2_ENABLED) || \
    !defined(CONFIG_SECURE_FLASH_ENC_ENABLED) || \
    !defined(CONFIG_NVS_ENCRYPTION) || \
    !defined(CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC)
    return ESP_ERR_NOT_SUPPORTED;
#else
    if (!esp_secure_boot_enabled() ||
        !esp_flash_encryption_enabled() ||
        esp_get_flash_encryption_mode()!=ESP_FLASH_ENC_MODE_RELEASE)
        return ESP_ERR_INVALID_STATE;
    if (!esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                  ESP_PARTITION_SUBTYPE_DATA_NVS,
                                  TG2_CURSOR_PART))
        return ESP_ERR_NOT_FOUND;
    if (!s3_n1b1_secure_store_ready()) return ESP_ERR_INVALID_STATE;
    return ESP_OK;
#endif
}

static esp_err_t load_record(const s3_tg_cursor_binding_t *binding,
                             cursor_record_t *record)
{
    if (!valid_binding(binding) || !record) return ESP_ERR_INVALID_ARG;
    esp_err_t rc=s3_tg_secure_cursor_preflight();
    if (rc!=ESP_OK) return rc;
    nvs_handle_t h=0;
    rc=nvs_open_from_partition(TG2_CURSOR_PART,TG2_CURSOR_NAMESPACE,
                               NVS_READONLY,&h);
    if (rc!=ESP_OK) return rc;
    size_t bytes=sizeof(*record);
    rc=nvs_get_blob(h,TG2_CURSOR_KEY,record,&bytes);
    nvs_close(h);
    if (rc!=ESP_OK) return rc;
    if (bytes!=sizeof(*record) || !valid_record(record,binding))
        return ESP_ERR_INVALID_STATE;
    return ESP_OK;
}

esp_err_t s3_tg_secure_cursor_read(const s3_tg_cursor_binding_t *binding,
                                    uint64_t *update_id)
{
    if (!update_id) return ESP_ERR_INVALID_ARG;
    *update_id=0U;
    if (!valid_binding(binding)) return ESP_ERR_INVALID_ARG;
    cursor_record_t record={0};
    const esp_err_t rc=load_record(binding,&record);
    if (rc==ESP_OK) *update_id=record.update_id;
    return rc;
}

esp_err_t s3_tg_secure_cursor_commit(const s3_tg_cursor_binding_t *binding,
                                      uint64_t update_id)
{
    if (!valid_binding(binding) || update_id==0U ||
        update_id>TG2_CURSOR_MAX_ID) return ESP_ERR_INVALID_ARG;
    cursor_record_t current={0};
    esp_err_t rc=load_record(binding,&current);
    if (rc!=ESP_OK) return rc;
    if (update_id<=current.update_id) return ESP_ERR_INVALID_STATE;

    nvs_handle_t h=0;
    rc=nvs_open_from_partition(TG2_CURSOR_PART,TG2_CURSOR_NAMESPACE,
                               NVS_READWRITE,&h);
    if (rc!=ESP_OK) return rc;

    /* A fresh read prevents stale local overwrites. Other writers must be
     * excluded by the system single-owner lock (not implemented here). */
    cursor_record_t seen={0};
    size_t bytes=sizeof(seen);
    rc=nvs_get_blob(h,TG2_CURSOR_KEY,&seen,&bytes);
    if (rc==ESP_OK &&
        (bytes!=sizeof(seen) ||
         !valid_record(&seen,binding) ||
         seen.update_id!=current.update_id))
        rc=ESP_ERR_INVALID_STATE;

    if (rc==ESP_OK) {
        seen.update_id=update_id;
        rc=nvs_set_blob(h,TG2_CURSOR_KEY,&seen,sizeof(seen));
        if (rc==ESP_OK) rc=nvs_commit(h);
    }
    nvs_close(h);
    if (rc!=ESP_OK) return rc;

    cursor_record_t persisted={0};
    rc=load_record(binding,&persisted);
    if (rc!=ESP_OK) return rc;
    return persisted.update_id==update_id ? ESP_OK : ESP_ERR_INVALID_STATE;
}

/* Initial cursor is created ONCE by an independently authorized owner
 * provisioning controller. This storage primitive does not authenticate
 * that controller and is never called from the diagnostic app_main.
 * A preexisting, even corrupt, record cannot be automatically overwritten.
 */
esp_err_t s3_tg_secure_cursor_seed_once(
    const s3_tg_cursor_binding_t *binding,uint64_t initial_cursor)
{
    if (!valid_binding(binding) || initial_cursor==0U ||
        initial_cursor>TG2_CURSOR_MAX_ID) return ESP_ERR_INVALID_ARG;

    esp_err_t rc=s3_tg_secure_cursor_preflight();
    if (rc!=ESP_OK) return rc;

    nvs_handle_t handle=0;
    rc=nvs_open_from_partition(TG2_CURSOR_PART,TG2_CURSOR_NAMESPACE,
                               NVS_READWRITE,&handle);
    if (rc!=ESP_OK) return rc;

    cursor_record_t existing={0};
    size_t bytes=sizeof(existing);
    rc=nvs_get_blob(handle,TG2_CURSOR_KEY,&existing,&bytes);
    if (rc==ESP_ERR_NVS_NOT_FOUND) {
        cursor_record_t fresh={
            .magic=TG2_CURSOR_MAGIC,
            .schema=TG2_CURSOR_SCHEMA,
            .provisioning_generation=binding->provisioning_generation,
            .owner_user_id=(uint64_t)binding->owner_user_id,
            .owner_private_chat_id=(uint64_t)binding->owner_private_chat_id,
            .update_id=initial_cursor
        };
        rc=nvs_set_blob(handle,TG2_CURSOR_KEY,&fresh,sizeof(fresh));
        if(rc==ESP_OK) rc=nvs_commit(handle);
    } else if(rc==ESP_OK) {
        rc=ESP_ERR_INVALID_STATE;
    }
    nvs_close(handle);
    if(rc!=ESP_OK) return rc;

    uint64_t readback=0U;
    rc=s3_tg_secure_cursor_read(binding,&readback);
    if (rc!=ESP_OK) return rc;
    return readback==initial_cursor ? ESP_OK : ESP_ERR_INVALID_STATE;
}
