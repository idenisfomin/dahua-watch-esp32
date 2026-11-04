#include "s3_tg_bot_menu.h"

#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned sends;
static bool fake_success;
static const char *reply;

static bool mock_post(void *ctx,const char *token,const char *json,size_t len,
                      char *out,size_t cap,size_t *out_len)
{
    (void)ctx;
    assert(!strcmp(token,"12345:FAKE_ONLY"));
    assert(json && len>0U && len<=S3_TG_MENU_REQUEST_CAP);
    assert(strstr(json,"\"scope\":{\"type\":\"chat\",\"chat_id\":110001}")!=NULL);
    assert(strstr(json,"\"delete\"")==NULL);
    ++sends;
    if(!fake_success) return false;
    const size_t n=strlen(reply);
    assert(n<cap);
    memcpy(out,reply,n);
    *out_len=n;
    return true;
}
static void positive(void)
{
    char json[S3_TG_MENU_REQUEST_CAP]={0};
    size_t len=0;
    assert(s3_tg_menu_build("110001",json,sizeof(json),&len));
    assert(len==strlen(json));
    cJSON *root=cJSON_Parse(json);
    assert(root);
    const cJSON *scope=cJSON_GetObjectItemCaseSensitive(root,"scope");
    const cJSON *commands=cJSON_GetObjectItemCaseSensitive(root,"commands");
    assert(cJSON_IsObject(scope));
    assert(cJSON_GetObjectItemCaseSensitive(scope,"chat_id")->valuedouble==110001);
    assert(cJSON_IsArray(commands) && cJSON_GetArraySize(commands)==7);
    for(int i=0;i<7;++i) {
        const cJSON *cmd=cJSON_GetArrayItem(commands,i);
        const cJSON *name=cJSON_GetObjectItemCaseSensitive(cmd,"command");
        const cJSON *description=cJSON_GetObjectItemCaseSensitive(cmd,"description");
        assert(cJSON_IsString(name) && cJSON_IsString(description));
        assert(name->valuestring[0]!='/');
        assert(strlen(description->valuestring)>=3);
    }
    cJSON_Delete(root);
    assert(s3_tg_menu_response_ok("{\"ok\":true,\"result\":true}",
                                  strlen("{\"ok\":true,\"result\":true}")));
    fake_success=true;reply="{\"ok\":true,\"result\":true}";sends=0;
    assert(s3_tg_menu_set_once(mock_post,NULL,"12345:FAKE_ONLY","110001"));
    assert(sends==1);
    puts("T_MENU_STATIC_SCOPE_AND_ACK_PASS");
}
static void negative(void)
{
    char json[S3_TG_MENU_REQUEST_CAP]={0};
    size_t n=77;
    assert(!s3_tg_menu_build("-100123",json,sizeof(json),&n) && n==0);
    assert(!s3_tg_menu_build("0",json,sizeof(json),&n));
    assert(!s3_tg_menu_build("garbage",json,sizeof(json),&n));
    assert(!s3_tg_menu_build("110001",json,10,&n) && n==0);
    assert(!s3_tg_menu_response_ok("{\"ok\":true,\"result\":false}",
                                    strlen("{\"ok\":true,\"result\":false}")));
    const char *bad[]={
       "{",
       "{\"ok\":true,\"result\":{}}",
       "{\"ok\":true,\"result\":true,\"result\":true}",
       "{\"ok\":true,\"result\":true} trailing",
       "{\"ok\":false,\"result\":true}",
    };
    for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);++i)
        assert(!s3_tg_menu_response_ok(bad[i],strlen(bad[i])));
    fake_success=false;reply="{\"ok\":true,\"result\":true}";
    sends=0;
    assert(!s3_tg_menu_set_once(mock_post,NULL,"12345:FAKE_ONLY","110001"));
    assert(sends==1);
    assert(!s3_tg_menu_set_once(mock_post,NULL,"bad","110001"));
    assert(sends==1);
    fake_success=true;
    reply="{\"ok\":true,\"result\":false}";
    assert(!s3_tg_menu_set_once(mock_post,NULL,"12345:FAKE_ONLY","110001"));
    assert(sends==2);
    puts("T_MENU_INVALID_INPUT_AND_NO_FALSE_SUCCESS_PASS");
}
int main(void)
{
    positive();negative();
    puts("S3_TGCM2_BOT_MENU_HOST_ALL_PASS");
}
