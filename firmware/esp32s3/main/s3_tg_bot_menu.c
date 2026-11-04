#include "s3_tg_bot_menu.h"

#include "cJSON.h"

#include <stdio.h>
#include <string.h>

/* Static, bounded, private owner menu. This is not an authorization check:
 * inbound parser separately verifies owner + private chat ID.
 * Keep BotCommand commands in sync with s3_tg_commands.classify().
 */
static const char menu_json_commands[]=
    "[{\"command\":\"start\",\"description\":\"Start Dahua Guard\"},"
    "{\"command\":\"help\",\"description\":\"List commands\"},"
    "{\"command\":\"status\",\"description\":\"Monitoring status\"},"
    "{\"command\":\"users\",\"description\":\"Verified account count\"},"
    "{\"command\":\"alerts\",\"description\":\"Alert queue status\"},"
    "{\"command\":\"mode\",\"description\":\"Auto-delete safety status\"},"
    "{\"command\":\"pause\",\"description\":\"Request safe suspension\"}]";

static void wipe(void *v,size_t n)
{
    volatile unsigned char *p=v;
    while(n--) *p++=0U;
}
static unsigned count_key(const cJSON *obj,const char *key)
{
    unsigned count=0U;
    if (!cJSON_IsObject(obj)) return 0U;
    for(const cJSON *it=obj->child;it;it=it->next)
        if(it->string && strcmp(it->string,key)==0) ++count;
    return count;
}
bool s3_tg_menu_build(const char *private_chat_id,
                      char *out,size_t capacity,size_t *written)
{
    if (written) *written=0U;
    if (!out || !capacity || !written) return false;
    out[0]=0;
    int64_t parsed=0;
    if (!s3_tg_valid_numeric_chat(private_chat_id,&parsed) ||
        parsed<=0 || capacity>S3_TG_MENU_REQUEST_CAP) return false;
    const int n=snprintf(out,capacity,
        "{\"commands\":%s,\"scope\":{\"type\":\"chat\",\"chat_id\":%s}}",
        menu_json_commands,private_chat_id);
    if (n<0 || (size_t)n>=capacity) {
        wipe(out,capacity);
        return false;
    }
    *written=(size_t)n;
    return true;
}
bool s3_tg_menu_response_ok(const char *json,size_t length)
{
    if (!json || !length || length>S3_TG_MENU_RESPONSE_CAP) return false;
    for (size_t i=0;i<length;++i) if (json[i]==0) return false;
    const char *end=NULL;
    cJSON *root=cJSON_ParseWithLengthOpts(json,length,&end,false);
    if (!root) return false;
    bool ok=false;
    do {
        if (!end || end>json+length ||
            !cJSON_IsObject(root) ||
            count_key(root,"ok")!=1U ||
            count_key(root,"result")!=1U) break;
        bool trailing=false;
        for (const char *p=end;p<json+length;++p)
            if (*p!=' ' && *p!='\t' && *p!='\r' && *p!='\n')
                trailing=true;
        if (trailing) break;
        ok=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"ok")) &&
           cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"result"));
    } while (0);
    cJSON_Delete(root);
    return ok;
}
bool s3_tg_menu_set_once(s3_tg_post_fn post,void *post_ctx,
                         const char *token,const char *owner_chat_id)
{
    if (!post || !s3_tg_valid_token(token)) return false;
    char request[S3_TG_MENU_REQUEST_CAP]={0};
    char response[S3_TG_MENU_RESPONSE_CAP]={0};
    size_t bytes=0U,got=0U;
    bool ok=s3_tg_menu_build(owner_chat_id,request,sizeof(request),&bytes);
    if (ok) {
        ok=post(post_ctx,token,request,bytes,
                response,sizeof(response),&got) &&
            s3_tg_menu_response_ok(response,got);
    }
    wipe(request,sizeof(request));
    wipe(response,sizeof(response));
    return ok;
}
