#ifndef S3_N2B2_ENVELOPE_H
#define S3_N2B2_ENVELOPE_H
#include "s3_n2b1_codec.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* EXPERIMENTAL / COMPILE-ONLY AES-256-GCM V2.
 * No real key / nonce allocator / trusted floor / NVS or production access.
 * Wire fields authenticated as 80-byte AAD; key identity is external fake.
 * Caller holds all buffers outside the FreeRTOS task stack. */
#define S3_N2B2_HEAD 80U
#define S3_N2B2_TAG 16U
#define S3_N2B2_NONCE 12U
#define S3_N2B2_COMMIT_BYTES 40U
#define S3_N2B2_MAX_ENVELOPE (S3_N2B2_HEAD + S3_N2B1_MAX_BYTES + S3_N2B2_TAG)
#define S3_N2B2_MARKER_MAX (S3_N2B2_HEAD + S3_N2B2_COMMIT_BYTES + S3_N2B2_TAG)
#define S3_N2B2_CHECKPOINT 1U
#define S3_N2B2_MARKER 2U

typedef struct {
    uint8_t device_id[16];
    uint8_t owner_id[16];
    uint32_t key_id;
    uint64_t owner_epoch;
    bool verified_external_identity; /* FAKE, never sufficient for production */
} s3_n2b2_identity_t;

/* Crypto operation performs authentication over AAD + ciphertext.
 * The caller's key context MUST be a separate checkpoint key-purpose domain.
 * Decipher callback must not release plaintext on invalid tag; wrapper wipes.
 * Host uses OpenSSL, ESP-IDF uses Mbed TLS compile-only adapter. */
typedef struct {
    bool (*seal)(void *ctx, const uint8_t nonce[S3_N2B2_NONCE],
                 const uint8_t *aad, size_t aad_len,
                 const uint8_t *plaintext, size_t len, uint8_t *ciphertext,
                 uint8_t tag[S3_N2B2_TAG]);
    bool (*open)(void *ctx, const uint8_t nonce[S3_N2B2_NONCE],
                 const uint8_t *aad, size_t aad_len,
                 const uint8_t *ciphertext, size_t len,
                 const uint8_t tag[S3_N2B2_TAG], uint8_t *plaintext);
    void *ctx;
} s3_n2b2_crypto_t;

typedef enum {
    S3_N2B2_ENV_OK = 0,
    S3_N2B2_ENV_INVALID,
    S3_N2B2_ENV_AUTH_FAIL
} s3_n2b2_env_result_t;

/* Identity fields are *caller-provided model inputs*; not hardware proofs.
 * Nonce uniqueness MUST be guaranteed by an external trusted allocator.
 * Seal never calls a CSPRNG or generates keys/nonces. */
s3_n2b2_env_result_t s3_n2b2_seal(
    const s3_n2b2_identity_t *identity, const s3_n2b2_crypto_t *crypto,
    unsigned slot, unsigned kind, uint64_t generation,
    const uint8_t nonce[S3_N2B2_NONCE],
    const uint8_t *plaintext, size_t length,
    uint8_t *out, size_t capacity, size_t *written);

/* All untrusted fields verified before output is released. On any error
 * output bytes are wiped and outputs length/gen are zero. */
s3_n2b2_env_result_t s3_n2b2_open(
    const s3_n2b2_identity_t *identity, const s3_n2b2_crypto_t *crypto,
    unsigned expected_slot, unsigned expected_kind,
    const uint8_t *encoded, size_t encoded_size,
    uint8_t *out_plaintext, size_t plaintext_capacity,
    size_t *written, uint64_t *verified_generation);

void s3_n2b2_wipe(void *data, size_t bytes);
#endif
