#include "s3_tg_owner_auth.h"
#include "s3_tg_secure_cursor.h"
#include "sdkconfig.h"
#include "esp_hmac.h"
#include "esp_efuse.h"
#include <string.h>
bool s3_tg_auth_hmac_espidf(void *ctx,const uint8_t *data,size_t n,
                           uint8_t out[32])
{
    if(!out) return false;
    memset(out,0,32);
    if(!ctx || !data || n!=S3_TG_AUTH_BYTES ||
       s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
#if defined(CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC)
    const unsigned key=*(const unsigned *)ctx;
    if(key>5U || key==(unsigned)CONFIG_NVS_SEC_HMAC_EFUSE_KEY_ID)
        return false;
    const esp_efuse_block_t block=(esp_efuse_block_t)(EFUSE_BLK_KEY0+key);
    if(esp_efuse_get_key_purpose(block)!=ESP_EFUSE_KEY_PURPOSE_HMAC_UP ||
       !esp_efuse_get_key_dis_read(block) ||
       !esp_efuse_get_key_dis_write(block) ||
       !esp_efuse_get_keypurpose_dis_write(block)) return false;
    if(esp_hmac_calculate((hmac_key_id_t)key,data,n,out)==ESP_OK) return true;
    volatile uint8_t *p=out;for(size_t i=0;i<32;++i) p[i]=0;
#endif
    return false;
}
