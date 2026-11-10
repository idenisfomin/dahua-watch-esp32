#ifndef S3_TG_OWNER_AUTH_H
#define S3_TG_OWNER_AUTH_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define S3_TG_AUTH_BYTES 112U
#define S3_TG_AUTH_WINDOW_MS UINT64_C(120000)
/* Single-owner core; external physical/entropy/config verifier is NOT implemented.
 * No Telegram, storage or production admission is performed here. */
typedef bool (*s3_tg_auth_mac_fn)(void *,const uint8_t *,size_t,uint8_t[32]);
typedef struct {
    uint8_t transcript[S3_TG_AUTH_BYTES];
    uint64_t deadline_ms,last_ms;
    unsigned attempts;
    bool active;
} s3_tg_auth_t;
bool s3_tg_auth_begin(s3_tg_auth_t *,const uint8_t device[16],
    const uint8_t nonce[32],uint64_t generation,uint64_t user,uint64_t chat,
    const uint8_t config_sha256[32],uint64_t now,bool physical_admitted);
bool s3_tg_auth_verify(s3_tg_auth_t *,const uint8_t tag[32],uint64_t now,
    bool physical_admitted,s3_tg_auth_mac_fn,void *);
void s3_tg_auth_cancel(s3_tg_auth_t *);
/* Compile-only hardware HMAC: context points to enrollment key ID (unsigned).
 * No key creation; requires separate protected HMAC_UP key from NVS. */
bool s3_tg_auth_hmac_espidf(void *,const uint8_t *,size_t,uint8_t[32]);
#endif
