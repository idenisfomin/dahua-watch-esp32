#include "s3_telegram_delivery.h"

#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define TG_CHAT_MAX_VALUE INT64_C(4503599627370496)

static size_t length_at_most(const char *s, size_t max)
{
    if (!s) return max + 1U;
    for (size_t i=0; i<=max; ++i) if (s[i]=='\0') return i;
    return max+1U;
}
static void wipe(void *v, size_t count)
{
    volatile unsigned char *p=v;
    while (count--) *p++=0;
}

bool s3_tg_valid_token(const char *token)
{
    const size_t n=length_at_most(token,S3_TG_TOKEN_MAX_BYTES);
    if (n<3U || n>S3_TG_TOKEN_MAX_BYTES) return false;
    size_t colon=0;
    for (size_t i=0;i<n;++i) {
        const char c=token[i];
        if (c==':') {if (colon || i==0U || i+1U==n) return false;colon=i;continue;}
        const bool digit=c>='0' && c<='9';
        if (colon==0U) {if (!digit) return false;}
        else if (!digit && !(c>='A' && c<='Z') &&
                 !(c>='a' && c<='z') && c!='_' && c!='-')
            return false;
    }
    return colon!=0U;
}

bool s3_tg_valid_numeric_chat(const char *s, int64_t *value)
{
    if (!s || !value) return false;
    const size_t n=length_at_most(s,20U);
    if (n==0U || n>20U) return false;
    const bool neg=s[0]=='-';
    if (neg && n==1U) return false;
    if ((!neg && n>1U && s[0]=='0') ||
        (neg && (s[1]=='0'))) return false;
    uint64_t v=0U;
    for (size_t i=neg?1U:0U;i<n;++i) {
        if (s[i]<'0' || s[i]>'9') return false;
        const unsigned digit=(unsigned)(s[i]-'0');
        if (v>((uint64_t)TG_CHAT_MAX_VALUE-digit)/10U) return false;
        v=v*10U+digit;
    }
    if (!v) return false;
    *value=neg?-(int64_t)v:(int64_t)v;
    return true;
}

static bool utf8_ok(const unsigned char *s, size_t n)
{
    size_t i=0U;
    while (i<n) {
        const unsigned char c=s[i++];
        if (c<0x80U) continue;
        size_t follow=0U;
        if (c>=0xC2U && c<=0xDFU) follow=1U;
        else if (c>=0xE0U && c<=0xEFU) follow=2U;
        else if (c>=0xF0U && c<=0xF4U) follow=3U;
        else return false;
        if (follow>n-i) return false;
        const unsigned char first=s[i];
        if ((first&0xC0U)!=0x80U) return false;
        if ((c==0xE0U && first<0xA0U) ||
            (c==0xEDU && first>=0xA0U) ||
            (c==0xF0U && first<0x90U) ||
            (c==0xF4U && first>=0x90U)) return false;
        for (size_t j=0;j<follow;++j)
            if ((s[i+j]&0xC0U)!=0x80U) return false;
        i+=follow;
    }
    return true;
}

static bool append(char *out,size_t capacity,size_t *used,
                   const char *s,size_t n)
{
    if (n>=capacity || *used>capacity-1U-n) return false;
    memcpy(out+*used,s,n);
    *used+=n;
    out[*used]='\0';
    return true;
}

bool s3_tg_build_message(const char *chat_id, const char *text,
                         char *out, size_t capacity, size_t *written)
{
    if (written) *written=0;
    if (!written || !out || !capacity) return false;
    out[0]='\0';
    int64_t chat=0;
    if (!s3_tg_valid_numeric_chat(chat_id,&chat)) return false;
    const size_t text_n=length_at_most(text,S3_TG_TEXT_MAX_BYTES);
    if (!text_n || text_n>S3_TG_TEXT_MAX_BYTES ||
        !utf8_ok((const unsigned char *)text,text_n)) return false;

    size_t used=0;
    if (!append(out,capacity,&used,"{\"chat_id\":",11U) ||
        !append(out,capacity,&used,chat_id,strlen(chat_id)) ||
        !append(out,capacity,&used,",\"text\":\"",9U)) return false;

    static const char hex[]="0123456789abcdef";
    for(size_t i=0;i<text_n;++i) {
        const unsigned char c=(unsigned char)text[i];
        if (c=='"' || c=='\\') {
            const char escaped[2]={'\\',(char)c};
            if (!append(out,capacity,&used,escaped,2U)) return false;
        } else if (c<0x20U) {
            char escaped[6]={'\\','u','0','0',hex[c>>4],hex[c&0xFU]};
            if (!append(out,capacity,&used,escaped,6U)) return false;
        } else {
            const char plain=(char)c;
            if (!append(out,capacity,&used,&plain,1U)) return false;
        }
    }
    if (!append(out,capacity,&used,"\"}",2U)) return false;
    *written=used;
    return true;
}

static unsigned count_key(const cJSON *obj,const char *key)
{
    unsigned count=0U;
    if (!cJSON_IsObject(obj)) return 0U;
    for(const cJSON *p=obj->child;p;p=p->next)
        if(p->string && strcmp(p->string,key)==0) ++count;
    return count;
}

static bool integral_in_range(const cJSON *node, double min, double max)
{
    return cJSON_IsNumber(node) &&
           isfinite(node->valuedouble) &&
           node->valuedouble>=min && node->valuedouble<=max &&
           floor(node->valuedouble)==node->valuedouble;
}

/* Bound the number and nesting of cJSON allocations before parsing.
 * Conservative: unusual deeply nested Bot API replies are not ACKed. */
static bool bounded_json_shape(const char *s,size_t n)
{
    unsigned depth=0U,nodes=0U;
    bool in_string=false,escaped=false;
    for(size_t i=0;i<n;++i) {
        const unsigned char c=(unsigned char)s[i];
        if (in_string) {
            if(escaped) escaped=false;
            else if(c=='\\') escaped=true;
            else if(c=='"') in_string=false;
            continue;
        }
        if(c=='"') {in_string=true;continue;}
        if(c=='{' || c=='[') {
            if(++depth>16U || ++nodes>96U) return false;
        } else if(c=='}' || c==']') {
            if(!depth) return false;
            --depth;
        } else if(c==':') {
            /* An object can contain many scalar properties without nesting. */
            if(++nodes>96U) return false;
        }
    }
    return !depth && !in_string;
}

bool s3_tg_response_ok(const char *json,size_t n,int64_t requested_chat)
{
    if (!json || !n || n>S3_TG_RESPONSE_CAP ||
        requested_chat==0 || requested_chat> TG_CHAT_MAX_VALUE ||
        requested_chat< -TG_CHAT_MAX_VALUE) return false;
    for (size_t i=0;i<n;++i) {
        if (json[i]==0) return false;
        if (i+5U<n && json[i]=='\\' && json[i+1U]=='u' &&
            json[i+2U]=='0' && json[i+3U]=='0' &&
            json[i+4U]=='0' && json[i+5U]=='0') return false;
    }
    if(!bounded_json_shape(json,n)) return false;
    const char *end=NULL;
    cJSON *root=cJSON_ParseWithLengthOpts(json,n,&end,false);
    if (!root) return false;
    bool ok=false;
    do {
        if (!end || end>json+n || !cJSON_IsObject(root)) break;
        bool trailing=false;
        for(const char *p=end;p<json+n;++p)
            if(*p!=' ' && *p!='\n' && *p!='\t' && *p!='\r')
                trailing=true;
        if(trailing || count_key(root,"ok")!=1U ||
           count_key(root,"result")!=1U) break;
        const cJSON *flag=cJSON_GetObjectItemCaseSensitive(root,"ok");
        const cJSON *result=cJSON_GetObjectItemCaseSensitive(root,"result");
        if (!cJSON_IsTrue(flag) || !cJSON_IsObject(result) ||
            count_key(result,"message_id")!=1U ||
            count_key(result,"chat")!=1U) break;
        const cJSON *mid=cJSON_GetObjectItemCaseSensitive(result,"message_id");
        const cJSON *chat=cJSON_GetObjectItemCaseSensitive(result,"chat");
        if (!integral_in_range(mid,1.0,2147483647.0) ||
            !cJSON_IsObject(chat) || count_key(chat,"id")!=1U) break;
        const cJSON *id=cJSON_GetObjectItemCaseSensitive(chat,"id");
        if (!integral_in_range(id,-(double)TG_CHAT_MAX_VALUE,
                                (double)TG_CHAT_MAX_VALUE) ||
            id->valuedouble!=(double)requested_chat) break;
        ok=true;
    } while (0);
    cJSON_Delete(root);
    return ok;
}

bool s3_tg_send_once(s3_tg_post_fn post,void *transport_ctx,
                     const char *token,const char *chat_id,
                     const char *text,s3_tg_buffers_t *buffers)
{
    if (!post || !buffers || !s3_tg_valid_token(token)) return false;
    int64_t chat=0;
    if (!s3_tg_valid_numeric_chat(chat_id,&chat)) return false;
    size_t body_len=0U,reply_len=0U;
    bool success=false;
    if (!s3_tg_build_message(chat_id,text,buffers->request,
                             sizeof(buffers->request),&body_len)) goto done;
    if (!post(transport_ctx,token,buffers->request,body_len,
              buffers->response,sizeof(buffers->response),&reply_len)) goto done;
    success=s3_tg_response_ok(buffers->response,reply_len,chat);
done:
    wipe(buffers,sizeof(*buffers)); /* HTTP client already released payload */
    return success;
}

bool s3_tg_deliver_pending(s3_account_monitor_t *monitor,
                           s3_tg_post_fn post,void *transport_ctx,
                           const char *token,const char *chat_id,
                           s3_tg_buffers_t *buffers)
{
    s3_account_alert_t item;
    if(!s3_account_monitor_peek(monitor,&item)) return false;
    const char *kind=NULL;
    switch(item.kind) {
        case S3_ALERT_ADDED: kind="ADDED";break;
        case S3_ALERT_REMOVED: kind="REMOVED";break;
        case S3_ALERT_CHANGED: kind="CHANGED";break;
        default:return false;
    }
    char text[256];
    const int n=snprintf(text,sizeof(text),
                        "Dahua account %s\nAccount: %s\nOld group: %s\nNew group: %s",
                        kind,item.name,item.old_group,item.new_group);
    if(n<=0 || (size_t)n>=sizeof(text)) {
        wipe(text,sizeof(text));
        return false;
    }
    const bool delivered=s3_tg_send_once(post,transport_ctx,token,
                                         chat_id,text,buffers);
    wipe(text,sizeof(text));
    return delivered && s3_account_monitor_ack(monitor,item.token,true);
}
