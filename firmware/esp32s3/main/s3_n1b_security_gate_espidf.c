#include "s3_n1b_security_gate.h"

#include "sdkconfig.h"
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"

/* This adapter observes existing runtime eFuse status and compile settings.
 * It neither generates keys nor initializes NVS; all unavailable evidence
 * stays UNKNOWN. A successful build is NOT proof of an enabled feature. */
void s3_n1b_sdk_probe_readonly(s3_n1b_evidence_t *evidence)
{
    if (!evidence) return;
    s3_n1b_evidence_reset(evidence);

#if defined(CONFIG_SECURE_BOOT_V2_ENABLED)
    evidence->secure_boot = esp_secure_boot_enabled()
        ? S3_N1B_YES : S3_N1B_NO;
#else
    evidence->secure_boot = S3_N1B_NO;
#endif

#if defined(CONFIG_SECURE_FLASH_ENC_ENABLED)
    const bool flash = esp_flash_encryption_enabled();
    evidence->flash_encryption = flash ? S3_N1B_YES : S3_N1B_NO;
    evidence->flash_release_mode =
        (flash && esp_get_flash_encryption_mode() == ESP_FLASH_ENC_MODE_RELEASE)
        ? S3_N1B_YES : S3_N1B_NO;
#else
    evidence->flash_encryption = S3_N1B_NO;
    evidence->flash_release_mode = S3_N1B_NO;
#endif

#if defined(CONFIG_NVS_ENCRYPTION)
    /* Build flag is NOT an authenticated secure-store readback. */
    evidence->nvs_encryption = S3_N1B_UNKNOWN;
#else
    evidence->nvs_encryption = S3_N1B_NO;
#endif
    /* Unknown until independently implemented, integrated and verified:
     * nvs_sec_provider, key protection, owner and secure storage readback. */
}
