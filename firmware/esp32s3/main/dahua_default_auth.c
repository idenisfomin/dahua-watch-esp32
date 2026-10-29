#include "dahua_default_auth.h"

#include <stdint.h>
#include <string.h>

#ifdef DAHUA_NATIVE_TEST
#include <CommonCrypto/CommonDigest.h>
#else
#include "mbedtls/md5.h"
#endif

#define NAME_MAX_BYTES 63U
#define CHALLENGE_MAX_BYTES 127U
#define PASSWORD_MAX_BYTES 127U
#define DIGEST_BYTES 16U
#define AUTH_INPUT_CAPACITY (NAME_MAX_BYTES + CHALLENGE_MAX_BYTES + PASSWORD_MAX_BYTES + 3U)

static void sensitive_clear(void *ptr, size_t n)
{
    volatile unsigned char *p = (volatile unsigned char *)ptr;
    while (n--) *p++ = 0U;
}

static bool checked_text(const char *s, size_t max_bytes, size_t *n)
{
    if (!s) return false;
    const size_t length = strnlen(s, max_bytes + 1U);
    if (length == 0U || length > max_bytes) return false;
    *n = length;
    return true;
}

static bool md5_buffer(const unsigned char *data, size_t len,
                       unsigned char result[DIGEST_BYTES])
{
#ifdef DAHUA_NATIVE_TEST
    if (len > UINT32_MAX) return false;
    /* macOS CommonCrypto is used only in host tests. */
    return CC_MD5(data, (CC_LONG)len, result) != NULL;
#else
    return mbedtls_md5(data, len, result) == 0;
#endif
}

static void hex_upper(const unsigned char digest[DIGEST_BYTES],
                      char output[DAHUA_DEFAULT_PROOF_HEX_SIZE])
{
    static const char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; i < DIGEST_BYTES; ++i) {
        output[2U * i] = hex[digest[i] >> 4U];
        output[2U * i + 1U] = hex[digest[i] & 15U];
    }
    output[32] = '\0';
}

bool dahua_default_md5_proof(const char *username, const char *realm,
                             const char *random, const char *password,
                             char output[DAHUA_DEFAULT_PROOF_HEX_SIZE])
{
    if (!output) return false;
    sensitive_clear(output, DAHUA_DEFAULT_PROOF_HEX_SIZE);
    size_t un = 0, rn = 0, nn = 0, pn = 0;
    if (!checked_text(username, NAME_MAX_BYTES, &un) ||
        !checked_text(realm, CHALLENGE_MAX_BYTES, &rn) ||
        !checked_text(random, CHALLENGE_MAX_BYTES, &nn) ||
        !checked_text(password, PASSWORD_MAX_BYTES, &pn)) {
        return false;
    }

    unsigned char input[AUTH_INPUT_CAPACITY] = { 0 };
    unsigned char digest[DIGEST_BYTES] = { 0 };
    char h1[DAHUA_DEFAULT_PROOF_HEX_SIZE] = { 0 };
    bool ok = false;
    size_t cursor = 0;

    /* H1: username : realm : password */
    memcpy(input + cursor, username, un); cursor += un;
    input[cursor++] = ':';
    memcpy(input + cursor, realm, rn); cursor += rn;
    input[cursor++] = ':';
    memcpy(input + cursor, password, pn); cursor += pn;
    if (!md5_buffer(input, cursor, digest)) goto finish;
    hex_upper(digest, h1);

    /* H2: username : random : uppercase hex(H1) */
    sensitive_clear(input, sizeof(input));
    cursor = 0;
    memcpy(input + cursor, username, un); cursor += un;
    input[cursor++] = ':';
    memcpy(input + cursor, random, nn); cursor += nn;
    input[cursor++] = ':';
    memcpy(input + cursor, h1, 32U); cursor += 32U;
    if (!md5_buffer(input, cursor, digest)) goto finish;
    hex_upper(digest, output);
    ok = true;

finish:
    sensitive_clear(input, sizeof(input));
    sensitive_clear(digest, sizeof(digest));
    sensitive_clear(h1, sizeof(h1));
    if (!ok) sensitive_clear(output, DAHUA_DEFAULT_PROOF_HEX_SIZE);
    return ok;
}
