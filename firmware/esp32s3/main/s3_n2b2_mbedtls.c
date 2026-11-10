#include "s3_n2b2_mbedtls.h"
#include "sdkconfig.h"
#include "mbedtls/gcm.h"

static bool input_ok(void *ctx, const uint8_t *nonce,
                     const uint8_t *aad, size_t aad_len,
                     const uint8_t *src, size_t len, uint8_t *dst)
{
    const s3_n2b2_mbedtls_key_t *k=(const s3_n2b2_mbedtls_key_t *)ctx;
    return k && k->key && k->key_len==32U && nonce && aad &&
           aad_len==S3_N2B2_HEAD && src && dst && len>0U &&
           len<=S3_N2B1_MAX_BYTES;
}
bool s3_n2b2_mbedtls_seal(
    void *ctx, const uint8_t nonce[S3_N2B2_NONCE],
    const uint8_t *aad, size_t aad_len,
    const uint8_t *plaintext, size_t len, uint8_t *ciphertext,
    uint8_t tag[S3_N2B2_TAG])
{
    if (!input_ok(ctx,nonce,aad,aad_len,plaintext,len,ciphertext) || !tag)
        return false;
#if defined(CONFIG_MBEDTLS_GCM_C)
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    const s3_n2b2_mbedtls_key_t *k=(const s3_n2b2_mbedtls_key_t *)ctx;
    int rc=mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,k->key,256U);
    if (rc==0)
        rc=mbedtls_gcm_crypt_and_tag(&gcm,MBEDTLS_GCM_ENCRYPT,
            len,nonce,S3_N2B2_NONCE,aad,aad_len,
            plaintext,ciphertext,S3_N2B2_TAG,tag);
    mbedtls_gcm_free(&gcm);
    if (rc==0) return true;
    s3_n2b2_wipe(ciphertext,len);
    s3_n2b2_wipe(tag,S3_N2B2_TAG);
#endif
    return false;
}
bool s3_n2b2_mbedtls_open(
    void *ctx, const uint8_t nonce[S3_N2B2_NONCE],
    const uint8_t *aad, size_t aad_len,
    const uint8_t *ciphertext, size_t len,
    const uint8_t tag[S3_N2B2_TAG], uint8_t *plaintext)
{
    if (!input_ok(ctx,nonce,aad,aad_len,ciphertext,len,plaintext) || !tag)
        return false;
#if defined(CONFIG_MBEDTLS_GCM_C)
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    const s3_n2b2_mbedtls_key_t *k=(const s3_n2b2_mbedtls_key_t *)ctx;
    int rc=mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,k->key,256U);
    if (rc==0)
        rc=mbedtls_gcm_auth_decrypt(&gcm,len,nonce,S3_N2B2_NONCE,
             aad,aad_len,tag,S3_N2B2_TAG,ciphertext,plaintext);
    mbedtls_gcm_free(&gcm);
    if (rc==0) return true;
#endif
    s3_n2b2_wipe(plaintext,len);
    return false;
}
