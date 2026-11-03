#ifndef S3_N2B2_MBEDTLS_H
#define S3_N2B2_MBEDTLS_H
#include "s3_n2b2_envelope.h"

/* Compile-only ESP-IDF/Mbed TLS adapter. The key is caller-owned RAM and
 * MUST originate from an independently authenticated device-bound key
 * source; such a source does NOT exist in this project today.
 * Not connected to app_main, provisioning, Wi-Fi, or storage. */
typedef struct {
    const uint8_t *key; /* externally owned exactly 32-byte key */
    size_t key_len;
} s3_n2b2_mbedtls_key_t;

bool s3_n2b2_mbedtls_seal(
    void *ctx, const uint8_t nonce[S3_N2B2_NONCE],
    const uint8_t *aad, size_t aad_len,
    const uint8_t *plaintext, size_t len, uint8_t *ciphertext,
    uint8_t tag[S3_N2B2_TAG]);
bool s3_n2b2_mbedtls_open(
    void *ctx, const uint8_t nonce[S3_N2B2_NONCE],
    const uint8_t *aad, size_t aad_len,
    const uint8_t *ciphertext, size_t len,
    const uint8_t tag[S3_N2B2_TAG], uint8_t *plaintext);
#endif
