#include "s3_n1b1_secure_storage.h"
#include "s3_tg_secure_cursor.h"
#include "s3_tg_owner_auth.h"
#include "nvs_sec_provider.h"
#include "esp_secure_boot.h"
#include "esp_flash_encrypt.h"
#include "esp_partition.h"
#include "esp_efuse.h"
#include "esp_hmac.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool sb=true,fe=true,release=true,part=true,rd=true,wr=true,pwr=true,purpose=true;
static int failure;
static unsigned registrations,derives,deinits,inits,macs;
static nvs_sec_scheme_t scheme;
static esp_partition_t partition={1};
bool esp_secure_boot_enabled(void){return sb;}
bool esp_flash_encryption_enabled(void){return fe;}
esp_flash_enc_mode_t esp_get_flash_encryption_mode(void){
    return release?ESP_FLASH_ENC_MODE_RELEASE:ESP_FLASH_ENC_MODE_DEVELOPMENT;
}
const esp_partition_t *esp_partition_find_first(int a,int b,const char *c){
    (void)a;(void)b;assert(!strcmp(c,"guard_sec"));return part?&partition:NULL;
}
bool esp_efuse_get_key_dis_read(esp_efuse_block_t b){(void)b;return rd;}
bool esp_efuse_get_key_dis_write(esp_efuse_block_t b){(void)b;return wr;}
bool esp_efuse_get_keypurpose_dis_write(esp_efuse_block_t b){(void)b;return pwr;}
esp_efuse_purpose_t esp_efuse_get_key_purpose(esp_efuse_block_t b){
    (void)b;return purpose?ESP_EFUSE_KEY_PURPOSE_HMAC_UP:(esp_efuse_purpose_t)0;
}
esp_err_t nvs_sec_provider_register_hmac(const nvs_sec_config_hmac_t *c,nvs_sec_scheme_t **s){
    assert(c && s);++registrations;*s=&scheme;return failure==1?ESP_FAIL:ESP_OK;
}
esp_err_t nvs_flash_read_security_cfg_v2(nvs_sec_scheme_t *s,nvs_sec_cfg_t *c){
    assert(s==&scheme);++derives;memset(c,0x5a,sizeof(*c));return failure==2?ESP_FAIL:ESP_OK;
}
esp_err_t nvs_flash_deinit_partition(const char *p){
    assert(!strcmp(p,"guard_sec"));++deinits;
    return failure==3?ESP_FAIL:(failure==6?ESP_OK:ESP_ERR_NVS_NOT_INITIALIZED);
}
esp_err_t nvs_flash_secure_init_partition(const char *p,nvs_sec_cfg_t *c){
    assert(!strcmp(p,"guard_sec") && c->eky[0]==0x5a && deinits>inits);
    ++inits;return failure==4?ESP_FAIL:ESP_OK;
}
esp_err_t nvs_sec_provider_deregister(nvs_sec_scheme_t *s){
    assert(s==&scheme);return failure==5?ESP_FAIL:ESP_OK;
}
esp_err_t esp_hmac_calculate(hmac_key_id_t k,const void *p,size_t n,uint8_t *out){
    assert(k==1 && p && n==112);++macs;memset(out,0x5a,32);
    return failure==7?ESP_FAIL:ESP_OK;
}
/* No storage primitive may be touched in this preflight test. */
esp_err_t nvs_open_from_partition(const char *a,const char *b,nvs_open_mode_t c,nvs_handle_t *d){
    (void)a;(void)b;(void)c;(void)d;assert(0);return ESP_FAIL;
}
esp_err_t nvs_get_blob(nvs_handle_t a,const char *b,void *c,size_t *d){
    (void)a;(void)b;(void)c;(void)d;assert(0);return ESP_FAIL;
}
esp_err_t nvs_set_blob(nvs_handle_t a,const char *b,const void *c,size_t d){
    (void)a;(void)b;(void)c;(void)d;assert(0);return ESP_FAIL;
}
esp_err_t nvs_commit(nvs_handle_t a){(void)a;assert(0);return ESP_FAIL;}
void nvs_close(nvs_handle_t a){(void)a;assert(0);}
int main(void){
    assert(!s3_n1b1_secure_store_ready());
    assert(s3_tg_secure_cursor_preflight()!=ESP_OK);
    assert(s3_n1b1_prepare_existing_secure_store()==ESP_OK);
    assert(s3_tg_secure_cursor_preflight()==ESP_OK);
    for(failure=1;failure<=5;++failure){
        assert(s3_n1b1_prepare_existing_secure_store()!=ESP_OK);
        assert(!s3_n1b1_secure_store_ready());
        assert(s3_tg_secure_cursor_preflight()!=ESP_OK);
    }
    failure=6;assert(s3_n1b1_prepare_existing_secure_store()==ESP_OK);
    failure=0;
    bool *conditions[]={&sb,&fe,&release,&part,&rd,&wr,&pwr,&purpose};
    for(size_t i=0;i<sizeof(conditions)/sizeof(conditions[0]);++i){
        *conditions[i]=false;unsigned before=registrations;
        assert(s3_n1b1_prepare_existing_secure_store()!=ESP_OK);
        assert(!s3_n1b1_secure_store_ready() && before==registrations);
        *conditions[i]=true;
    }
    assert(s3_n1b1_prepare_existing_secure_store()==ESP_OK);
    uint8_t data[112]={0},out[32];unsigned key=1;
    assert(s3_tg_auth_hmac_espidf(&key,data,112,out) && macs==1);
    key=0;assert(!s3_tg_auth_hmac_espidf(&key,data,112,out));
    key=6;assert(!s3_tg_auth_hmac_espidf(&key,data,112,out));key=1;
    rd=false;assert(!s3_tg_auth_hmac_espidf(&key,data,112,out));rd=true;
    failure=7;assert(!s3_tg_auth_hmac_espidf(&key,data,112,out));
    for(size_t i=0;i<32;++i)assert(out[i]==0);
    failure=0;s3_n1b1_revoke_secure_store();
    assert(s3_tg_secure_cursor_preflight()!=ESP_OK);
    assert(!s3_tg_auth_hmac_espidf(&key,data,112,out));
    printf("TGCM4_PROTECTED_INIT_PASS derives=%u inits=%u\n",derives,inits);
}
