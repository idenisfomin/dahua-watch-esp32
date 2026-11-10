#include "s3_n1b1_secure_storage.h"

#include "sdkconfig.h"
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"
#include "esp_partition.h"
#include "nvs_flash.h"

#if defined(CONFIG_NVS_ENCRYPTION) && defined(CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC)
#include "nvs_sec_provider.h"
#include "esp_efuse.h"
#include <string.h>
#endif

/* Separate namespace/partition; NEVER upgrade a legacy plaintext 'nvs'
 * partition by merely enabling encryption or relabeling existing bytes. */
static const char *const secure_partition_label = "guard_sec";

static bool prepared;
bool s3_n1b1_secure_store_ready(void) { return prepared; }
void s3_n1b1_revoke_secure_store(void) { prepared=false; }

esp_err_t s3_n1b1_prepare_existing_secure_store(void)
{
    prepared=false;
#if !defined(CONFIG_SECURE_BOOT_V2_ENABLED) ||     !defined(CONFIG_SECURE_FLASH_ENC_ENABLED) ||     !defined(CONFIG_NVS_ENCRYPTION) ||     !defined(CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC)
    (void)secure_partition_label;
    return ESP_ERR_NOT_SUPPORTED;
#else
    if (!esp_secure_boot_enabled() ||
        !esp_flash_encryption_enabled() ||
        esp_get_flash_encryption_mode() != ESP_FLASH_ENC_MODE_RELEASE) {
        return ESP_ERR_INVALID_STATE;
    }
    if (CONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID < 0 ||
        CONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID > 5 ||
        !esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                  ESP_PARTITION_SUBTYPE_DATA_NVS,
                                  secure_partition_label)) {
        return ESP_ERR_NOT_FOUND;
    }

    const esp_efuse_block_t block=(esp_efuse_block_t)
        (EFUSE_BLK_KEY0+CONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID);
    if (esp_efuse_get_key_purpose(block)!=ESP_EFUSE_KEY_PURPOSE_HMAC_UP ||
        !esp_efuse_get_key_dis_read(block) ||
        !esp_efuse_get_key_dis_write(block) ||
        !esp_efuse_get_keypurpose_dis_write(block)) return ESP_ERR_INVALID_STATE;

    /* Require previously provisioned HMAC key, not generate_keys_v2().
     * The provider validates that the eFuse key is the expected purpose. */
    nvs_sec_config_hmac_t hmac_cfg=NVS_SEC_PROVIDER_CFG_HMAC_DEFAULT();
    nvs_sec_scheme_t *scheme=NULL;
    esp_err_t rc=nvs_sec_provider_register_hmac(&hmac_cfg,&scheme);
    if (rc != ESP_OK || !scheme) {
        return (rc == ESP_OK) ? ESP_ERR_INVALID_STATE : rc;
    }

    nvs_sec_cfg_t derived={0};
    rc=nvs_flash_read_security_cfg_v2(scheme,&derived);
    if (rc == ESP_OK) {
        /* IDF secure_init returns OK for an already initialized partition,
         * even if initialized without encryption. Retire it first.
         * Single owner and no published handles are required. HIL ONLY. */
        rc=nvs_flash_deinit_partition(secure_partition_label);
        if (rc==ESP_OK || rc==ESP_ERR_NVS_NOT_INITIALIZED)
            rc=nvs_flash_secure_init_partition(secure_partition_label,&derived);
    }
    /* Keys are not logged or stored in a plaintext partition. */
    volatile unsigned char *p=(volatile unsigned char *)&derived;
    for (size_t i=0;i<sizeof(derived);i++)p[i]=0;
    esp_err_t cleanup=nvs_sec_provider_deregister(scheme);
    if (rc == ESP_OK && cleanup != ESP_OK) rc=cleanup;
    prepared=(rc==ESP_OK);
    return rc;
#endif
}
