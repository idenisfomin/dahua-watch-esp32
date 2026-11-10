#include "s3_n2b2_envelope.h"
#include <limits.h>
#include <string.h>

_Static_assert(S3_N2B2_MAX_ENVELOPE == 27912U, "envelope bound changed");
static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i=0; i<4U; ++i) p[i]=(uint8_t)(v>>(8U*i));
}
static void put64(uint8_t *p, uint64_t v)
{
    for (unsigned i=0; i<8U; ++i) p[i]=(uint8_t)(v>>(8U*i));
}
static uint32_t get32(const uint8_t *p)
{
    uint32_t v=0;
    for (unsigned i=0; i<4U; ++i) v|=(uint32_t)p[i]<<(8U*i);
    return v;
}
static uint64_t get64(const uint8_t *p)
{
    uint64_t v=0;
    for (unsigned i=0; i<8U; ++i) v|=(uint64_t)p[i]<<(8U*i);
    return v;
}
void s3_n2b2_wipe(void *data, size_t bytes)
{
    if (data == NULL) return;
    volatile uint8_t *p=(volatile uint8_t *)data;
    while (bytes--) *p++=0U;
}
static bool ident_ok(const s3_n2b2_identity_t *i)
{
    if (!i || !i->verified_external_identity || !i->key_id ||
        !i->owner_epoch) return false;
    unsigned dev=0, owner=0;
    for (size_t k=0; k<16U; ++k) {
        dev |= i->device_id[k];
        owner |= i->owner_id[k];
    }
    return dev!=0 && owner!=0;
}
static bool shape_ok(unsigned slot, unsigned kind, size_t len,
                     uint64_t generation)
{
    return slot<2U && generation>0U && generation<UINT64_MAX &&
           ((kind==S3_N2B2_CHECKPOINT &&
              len>=S3_N2B1_HEADER_BYTES && len<=S3_N2B1_MAX_BYTES) ||
            (kind==S3_N2B2_MARKER && len==S3_N2B2_COMMIT_BYTES));
}

s3_n2b2_env_result_t s3_n2b2_seal(
    const s3_n2b2_identity_t *identity, const s3_n2b2_crypto_t *crypto,
    unsigned slot, unsigned kind, uint64_t generation,
    const uint8_t nonce[S3_N2B2_NONCE],
    const uint8_t *plaintext, size_t length,
    uint8_t *out, size_t capacity, size_t *written)
{
    if (written) *written=0;
    if (!ident_ok(identity) || !crypto || !crypto->seal ||
        !nonce || !plaintext || !out || !written ||
        !shape_ok(slot,kind,length,generation) ||
        capacity < S3_N2B2_HEAD + length + S3_N2B2_TAG)
        return S3_N2B2_ENV_INVALID;

    uint8_t *const header=out;
    memset(header,0,S3_N2B2_HEAD);
    memcpy(header,"DG2R",4U);
    header[4]=2U;
    header[5]=1U; /* AES-256-GCM, 128-bit tag */
    header[6]=(uint8_t)kind;
    header[7]=(uint8_t)slot;
    put32(header+8U,identity->key_id);
    memcpy(header+12U,identity->device_id,16U);
    memcpy(header+28U,identity->owner_id,16U);
    put64(header+44U,identity->owner_epoch);
    put64(header+52U,generation);
    memcpy(header+60U,nonce,S3_N2B2_NONCE);
    put32(header+72U,(uint32_t)length);
    if (!crypto->seal(crypto->ctx,nonce,header,S3_N2B2_HEAD,
                      plaintext,length,out+S3_N2B2_HEAD,
                      out+S3_N2B2_HEAD+length)) {
        s3_n2b2_wipe(out,S3_N2B2_HEAD+length+S3_N2B2_TAG);
        return S3_N2B2_ENV_AUTH_FAIL;
    }
    *written=S3_N2B2_HEAD+length+S3_N2B2_TAG;
    return S3_N2B2_ENV_OK;
}

s3_n2b2_env_result_t s3_n2b2_open(
    const s3_n2b2_identity_t *identity, const s3_n2b2_crypto_t *crypto,
    unsigned expected_slot, unsigned expected_kind,
    const uint8_t *encoded, size_t encoded_size,
    uint8_t *out_plaintext, size_t plaintext_capacity,
    size_t *written, uint64_t *verified_generation)
{
    if (written) *written=0U;
    if (verified_generation) *verified_generation=0U;
    if (out_plaintext) s3_n2b2_wipe(out_plaintext,plaintext_capacity);
    if (!ident_ok(identity) || !crypto || !crypto->open ||
        !out_plaintext || !written || !verified_generation ||
        !encoded || encoded_size<S3_N2B2_HEAD+S3_N2B2_TAG ||
        encoded_size>S3_N2B2_MAX_ENVELOPE || expected_slot>=2U ||
        (expected_kind!=S3_N2B2_CHECKPOINT && expected_kind!=S3_N2B2_MARKER))
        return S3_N2B2_ENV_INVALID;

    const uint8_t *const h=encoded;
    const uint32_t len=get32(h+72U);
    const uint64_t gen=get64(h+52U);
    if (memcmp(h,"DG2R",4U)!=0 ||
        h[4]!=2U || h[5]!=1U || h[6]!=expected_kind ||
        h[7]!=expected_slot || get32(h+8U)!=identity->key_id ||
        memcmp(h+12U,identity->device_id,16U)!=0 ||
        memcmp(h+28U,identity->owner_id,16U)!=0 ||
        get64(h+44U)!=identity->owner_epoch ||
        get32(h+76U)!=0U ||
        !shape_ok(expected_slot,expected_kind,len,gen) ||
        len>plaintext_capacity ||
        (size_t)len+S3_N2B2_HEAD+S3_N2B2_TAG!=encoded_size)
        return S3_N2B2_ENV_INVALID;

    if (!crypto->open(crypto->ctx,h+60U,h,S3_N2B2_HEAD,
                      h+S3_N2B2_HEAD,len,
                      h+S3_N2B2_HEAD+len,out_plaintext)) {
        s3_n2b2_wipe(out_plaintext,plaintext_capacity);
        return S3_N2B2_ENV_AUTH_FAIL;
    }
    *written=len;
    *verified_generation=gen;
    return S3_N2B2_ENV_OK;
}
