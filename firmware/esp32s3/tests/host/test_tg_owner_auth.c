#include "s3_tg_owner_auth.h"
#include <CommonCrypto/CommonHMAC.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* Public synthetic key, never an enrollment credential. */
static const uint8_t key[32]={1,2,3};
static bool mac(void *ctx,const uint8_t *p,size_t n,uint8_t out[32]) {
    (void)ctx;CCHmac(kCCHmacAlgSHA256,key,sizeof(key),p,n,out);return true;
}
static bool fail(void *ctx,const uint8_t *p,size_t n,uint8_t out[32]) {
    (void)ctx;(void)p;(void)n;memset(out,0xa5,32);return false;
}
static uint8_t device[16]={1},nonce[32]={2},hash[32]={3};
static s3_tg_auth_t session;
static uint8_t tag[32];
static void start(void) {
    s3_tg_auth_cancel(&session);
    assert(s3_tg_auth_begin(&session,device,nonce,7,110001,110001,hash,10,true));
    assert(mac(NULL,session.transcript,S3_TG_AUTH_BYTES,tag));
}
static void erased(void) {
    const uint8_t *p=(const uint8_t *)&session;
    for(size_t i=0;i<sizeof(session);++i) assert(p[i]==0);
}
int main(void) {
    start();
    /* Independent RFC 4231 case 1 validates the host HMAC backend. */
    uint8_t rfc_key[20],rfc_tag[32];memset(rfc_key,0x0b,20);
    const uint8_t expected[32]={0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,
      0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,0x88,0x1d,0xc2,0x00,
      0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7};
    CCHmac(kCCHmacAlgSHA256,rfc_key,20,"Hi There",8,rfc_tag);
    assert(!memcmp(rfc_tag,expected,32));
    uint8_t wire[112]={0};memcpy(wire,"TGCM4-A1",8);
    wire[8]=1;wire[24]=2;wire[56]=7;
    wire[64]=wire[72]=0xb1;wire[65]=wire[73]=0xad;wire[66]=wire[74]=1;
    wire[80]=3;assert(!memcmp(wire,session.transcript,112));
    assert(s3_tg_auth_verify(&session,tag,11,true,mac,NULL));erased();
    assert(!s3_tg_auth_verify(&session,tag,12,true,mac,NULL));
    for(size_t i=0;i<112;++i) {
        start();session.transcript[i]^=1;
        assert(!s3_tg_auth_verify(&session,tag,11,true,mac,NULL));
    }
    for(size_t i=0;i<32;++i) {
        start();tag[i]^=1;assert(!s3_tg_auth_verify(&session,tag,11,true,mac,NULL));
    }
    start();tag[0]^=1;
    for(unsigned i=0;i<3;++i) assert(!s3_tg_auth_verify(&session,tag,11+i,true,mac,NULL));
    erased();tag[0]^=1;assert(!s3_tg_auth_verify(&session,tag,14,true,mac,NULL));
    start();assert(!s3_tg_auth_verify(&session,tag,120010,true,mac,NULL));erased();
    start();assert(!s3_tg_auth_verify(&session,tag,9,true,mac,NULL));erased();
    start();assert(!s3_tg_auth_verify(&session,tag,11,false,mac,NULL));erased();
    start();assert(!s3_tg_auth_verify(&session,tag,11,true,fail,NULL));erased();
    start();uint8_t old_tag[32];memcpy(old_tag,tag,32);
    s3_tg_auth_cancel(&session);nonce[1]=1;
    assert(s3_tg_auth_begin(&session,device,nonce,7,110001,110001,hash,10,true));
    assert(!s3_tg_auth_verify(&session,old_tag,11,true,mac,NULL));nonce[1]=0;
    start();s3_tg_auth_cancel(&session);erased();
    assert(!s3_tg_auth_verify(&session,tag,11,true,mac,NULL));
    assert(!s3_tg_auth_begin(&session,device,nonce,7,1,1,hash,UINT64_MAX,true));
    assert(!s3_tg_auth_begin(&session,device,nonce,7,1,1,hash,1,false));
    uint8_t zero[32]={0};
    assert(!s3_tg_auth_begin(&session,device,zero,7,1,1,hash,1,true));
    assert(!s3_tg_auth_begin(&session,device,nonce,0,1,1,hash,1,true));
    assert(!s3_tg_auth_begin(&session,device,nonce,7,0,1,hash,1,true));
    start();assert(!s3_tg_auth_begin(&session,device,nonce,7,1,1,hash,1,true));erased();
    printf("TGCM4_AUTH_PASS sizeof=%zu RFC4231 + 144 tamper positions\n",sizeof(session));
}
