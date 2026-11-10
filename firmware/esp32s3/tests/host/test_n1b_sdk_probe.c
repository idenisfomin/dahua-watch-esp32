#include "s3_n1b_security_gate.h"
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"

#include <assert.h>
#include <stdio.h>

static bool boot,flash;
static esp_flash_enc_mode_t mode;
bool esp_secure_boot_enabled(void){return boot;}
bool esp_flash_encryption_enabled(void){return flash;}
esp_flash_enc_mode_t esp_get_flash_encryption_mode(void){return mode;}

static void other_fields_unknown(const s3_n1b_evidence_t *e)
{
    assert(e->protected_key_source==S3_N1B_UNKNOWN);
    assert(e->authenticated_owner==S3_N1B_UNKNOWN);
    assert(e->verified_secure_readback==S3_N1B_UNKNOWN);
#if defined(CONFIG_NVS_ENCRYPTION)
    assert(e->nvs_encryption==S3_N1B_UNKNOWN);
#else
    assert(e->nvs_encryption==S3_N1B_NO);
#endif
    assert(s3_n1b_evaluate(e)!=S3_N1B_ALLOW_MODEL_ONLY);
}
int main(void)
{
    s3_n1b_sdk_probe_readonly(NULL);
    s3_n1b_evidence_t e;
    boot=false;flash=false;mode=ESP_FLASH_ENC_MODE_DISABLED;
    s3_n1b_sdk_probe_readonly(&e);
    other_fields_unknown(&e);
    assert(e.secure_boot==S3_N1B_NO);
    boot=true;flash=true;mode=ESP_FLASH_ENC_MODE_RELEASE;
    s3_n1b_sdk_probe_readonly(&e);
    other_fields_unknown(&e);
#if defined(CONFIG_SECURE_BOOT_V2_ENABLED)
    assert(e.secure_boot==S3_N1B_YES);
#else
    assert(e.secure_boot==S3_N1B_NO);
#endif
#if defined(CONFIG_SECURE_FLASH_ENC_ENABLED)
    assert(e.flash_encryption==S3_N1B_YES);
    assert(e.flash_release_mode==S3_N1B_YES);
    mode=ESP_FLASH_ENC_MODE_DEVELOPMENT;
    s3_n1b_sdk_probe_readonly(&e);
    assert(e.flash_encryption==S3_N1B_YES);
    assert(e.flash_release_mode==S3_N1B_NO);
    flash=false;
    s3_n1b_sdk_probe_readonly(&e);
    assert(e.flash_encryption==S3_N1B_NO);
    assert(e.flash_release_mode==S3_N1B_NO);
#else
    assert(e.flash_encryption==S3_N1B_NO);
    assert(e.flash_release_mode==S3_N1B_NO);
#endif
    puts("S3_N1B0_SDK_PROBE_PASS");
    return 0;
}
