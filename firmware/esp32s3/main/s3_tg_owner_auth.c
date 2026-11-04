#include "s3_tg_owner_auth.h"
#include <string.h>
static void wipe(void *v,size_t n) {
    volatile uint8_t *p=v; while(n--) *p++=0;
}
static bool nonzero(const uint8_t *p,size_t n) {
    uint8_t v=0; for(size_t i=0;i<n;++i) v|=p[i]; return v!=0;
}
static void le64(uint8_t *p,uint64_t n) {
    for(unsigned i=0;i<8;++i) p[i]=(uint8_t)(n>>(8U*i));
}
void s3_tg_auth_cancel(s3_tg_auth_t *s) { if(s) wipe(s,sizeof(*s)); }
bool s3_tg_auth_begin(s3_tg_auth_t *s,const uint8_t device[16],
    const uint8_t nonce[32],uint64_t generation,uint64_t user,uint64_t chat,
    const uint8_t hash[32],uint64_t now,bool physical)
{
    if(!s) return false;
    /* Caller initializes session to zero; re-entry consumes pending session. */
    if(s->active) { s3_tg_auth_cancel(s); return false; }
    s3_tg_auth_cancel(s);
    if(!physical || !device || !nonce || !hash || !nonzero(device,16) ||
       !nonzero(nonce,32) || !nonzero(hash,32) || !generation || !user ||
       !chat || user>UINT64_C(4503599627370495) ||
       chat>UINT64_C(4503599627370495) ||
       now>UINT64_MAX-S3_TG_AUTH_WINDOW_MS) return false;
    memcpy(s->transcript,"TGCM4-A1",8);
    memcpy(s->transcript+8,device,16);
    memcpy(s->transcript+24,nonce,32);
    le64(s->transcript+56,generation);
    le64(s->transcript+64,user);
    le64(s->transcript+72,chat);
    memcpy(s->transcript+80,hash,32);
    s->last_ms=now;s->deadline_ms=now+S3_TG_AUTH_WINDOW_MS;
    s->active=true;return true;
}
bool s3_tg_auth_verify(s3_tg_auth_t *s,const uint8_t tag[32],uint64_t now,
    bool physical,s3_tg_auth_mac_fn mac,void *ctx)
{
    if(!s) return false;
    if(!s->active || !physical || !tag || !mac || now<s->last_ms ||
       now>=s->deadline_ms || s->attempts>=3U) {
        s3_tg_auth_cancel(s);return false;
    }
    s->last_ms=now;++s->attempts;
    uint8_t expected[32]={0};
    if(!mac(ctx,s->transcript,sizeof(s->transcript),expected)) {
        wipe(expected,sizeof(expected));s3_tg_auth_cancel(s);return false;
    }
    uint8_t diff=0;
    for(size_t i=0;i<32;++i) diff|=(uint8_t)(tag[i]^expected[i]);
    wipe(expected,sizeof(expected));
    const bool ok=diff==0;
    if(ok || s->attempts==3U) s3_tg_auth_cancel(s);
    return ok;
}
