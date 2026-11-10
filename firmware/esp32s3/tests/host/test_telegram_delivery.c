#include "s3_telegram_delivery.h"
#include "cJSON.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char token[]="12345:MOCK_ONLY";
static const char chat[]="-100123";
static const char success[]=
    "{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}";
static const char wrong_chat[]=
    "{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100124}}}";

typedef struct {
    const char *reply;
    bool http_success;
    unsigned count;
} fake_transport_t;

static bool post(void *v,const char *secret,const char *json,size_t n,
                 char *response,size_t cap,size_t *len)
{
    fake_transport_t *f=v;
    ++f->count;
    assert(strcmp(secret,token)==0);
    assert(json && n>12 && json[0]=='{');
    if(!f->http_success) return false;
    const size_t bytes=strlen(f->reply);
    assert(bytes<=cap);
    memcpy(response,f->reply,bytes);
    *len=bytes;
    return true;
}

static void check_reply(const char *reply,bool valid)
{
    assert(s3_tg_response_ok(reply,strlen(reply),-100123)==valid);
}

static void test_envelope(void)
{
    check_reply(success,true);
    check_reply(wrong_chat,false);
    check_reply("{\"ok\":false,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":1,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":null}",false);
    check_reply("{\"ok\":true}",false);
    check_reply("{\"ok\":true,\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":{},\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":0,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":1.5,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":24,\"message_id\":25,\"chat\":{\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":\"-100123\"}}}",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123,\"id\":-100123}}}",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}TAIL",false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}} \n\t",true);
    char nested[50];
    for(size_t k=0;k<20;++k) nested[k]='[';
    for(size_t k=0;k<20;++k) nested[20+k]=']';
    nested[40]=0;
    check_reply(nested,false);
    check_reply("{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}},\"unexpected\":\"\\u0000\"}",false);
    char padded[S3_TG_RESPONSE_CAP+1U];
    memset(padded,'X',sizeof(padded));
    assert(!s3_tg_response_ok(padded,sizeof(padded),-100123));
    assert(!s3_tg_response_ok(success,0,-100123));
    assert(!s3_tg_response_ok(success,strlen(success),0));
    char hidden[128];
    assert(strlen(success)+1<sizeof(hidden));
    memcpy(hidden,success,strlen(success));
    hidden[strlen(success)]=0;
    assert(!s3_tg_response_ok(hidden,strlen(success)+1,-100123));
    puts("TG_RESPONSE_NEGATIVE_ORACLE_PASS");
}

static void test_chat_token(void)
{
    int64_t id=0;
    assert(s3_tg_valid_token(token));
    assert(!s3_tg_valid_token("abc:wrong"));
    assert(!s3_tg_valid_token("123:not/valid"));
    assert(!s3_tg_valid_token("123:"));
    assert(!s3_tg_valid_token("12:ab:cd"));
    assert(!s3_tg_valid_token(NULL));
    assert(s3_tg_valid_numeric_chat("-100123",&id) && id==-100123);
    assert(s3_tg_valid_numeric_chat("4503599627370496",&id));
    assert(!s3_tg_valid_numeric_chat("4503599627370497",&id));
    assert(!s3_tg_valid_numeric_chat("-0",&id));
    assert(!s3_tg_valid_numeric_chat("00",&id));
    assert(!s3_tg_valid_numeric_chat("@mychannel",&id));
    assert(!s3_tg_valid_numeric_chat("+123",&id));
    assert(!s3_tg_valid_numeric_chat("-",&id));
    assert(!s3_tg_valid_numeric_chat("12a3",&id));
    puts("TG_TOKEN_CHAT_VALIDATION_PASS");
}

static void test_build(void)
{
    char json[S3_TG_REQUEST_CAP];
    size_t n=0;
    const char *txt="A\nB\t\"C\"\\ and \xc3\xa9";
    assert(s3_tg_build_message(chat,txt,json,sizeof(json),&n));
    cJSON *root=cJSON_ParseWithLength(json,n);
    assert(root);
    assert(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(root,"text")));
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(root,"text")->valuestring,txt)==0);
    assert(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root,"chat_id")));
    assert(cJSON_GetObjectItemCaseSensitive(root,"chat_id")->valuedouble==-100123.0);
    cJSON_Delete(root);

    assert(!s3_tg_build_message(chat,"",json,sizeof(json),&n));
    assert(!s3_tg_build_message("@invalid","hi",json,sizeof(json),&n));
    const char wrong_utf8[]={(char)0xc0,(char)0x80,0};
    assert(!s3_tg_build_message(chat,wrong_utf8,json,sizeof(json),&n));
    const char truncated_utf8[]={(char)0xe2,(char)0x82,0};
    assert(!s3_tg_build_message(chat,truncated_utf8,json,sizeof(json),&n));
    const char surrogate[]={(char)0xed,(char)0xa0,(char)0x80,0};
    assert(!s3_tg_build_message(chat,surrogate,json,sizeof(json),&n));
    const char overmax[]={(char)0xf4,(char)0x90,(char)0x80,(char)0x80,0};
    assert(!s3_tg_build_message(chat,overmax,json,sizeof(json),&n));

    char text[S3_TG_TEXT_MAX_BYTES+2U];
    memset(text,'x',S3_TG_TEXT_MAX_BYTES);
    text[S3_TG_TEXT_MAX_BYTES]=0;
    assert(s3_tg_build_message(chat,text,json,sizeof(json),&n));
    text[S3_TG_TEXT_MAX_BYTES]='x';
    text[S3_TG_TEXT_MAX_BYTES+1]=0;
    assert(!s3_tg_build_message(chat,text,json,sizeof(json),&n));

    char control[S3_TG_TEXT_MAX_BYTES+1U];
    memset(control,1,S3_TG_TEXT_MAX_BYTES);
    control[S3_TG_TEXT_MAX_BYTES]=0;
    assert(s3_tg_build_message(chat,control,json,sizeof(json),&n));
    assert(n<S3_TG_REQUEST_CAP);
    assert(!s3_tg_build_message(chat,control,json,n,&n));
    puts("TG_JSON_UTF8_BOUNDARIES_PASS");
}

static s3_account_monitor_t monitor;
static s3_tg_buffers_t buffers;

static void test_ack(void)
{
    users_snapshot_t start={0},future={0};
    start.validated_complete=future.validated_complete=1;
    start.count=1;
    strcpy(start.users[0].name,"admin");
    future=start;
    future.count=2;
    strcpy(future.users[1].name,"guest");
    s3_account_monitor_init(&monitor);
    assert(s3_account_monitor_approve_baseline(&monitor,&start,true));
    assert(s3_account_monitor_observe(&monitor,&future)==S3_MONITOR_STAGED);
    s3_account_alert_t evt;
    assert(s3_account_monitor_peek(&monitor,&evt));
    const uint64_t original_token=evt.token;

    fake_transport_t f={.reply=success,.http_success=false};
    assert(!s3_tg_deliver_pending(&monitor,post,&f,token,chat,&buffers));
    assert(monitor.baseline.count==1);
    assert(s3_account_monitor_peek(&monitor,&evt) && evt.token==original_token);
    f.http_success=true;
    f.reply=wrong_chat;
    assert(!s3_tg_deliver_pending(&monitor,post,&f,token,chat,&buffers));
    assert(monitor.baseline.count==1);
    f.reply=success;
    assert(s3_tg_deliver_pending(&monitor,post,&f,token,chat,&buffers));
    assert(monitor.baseline.count==2);
    assert(!s3_account_monitor_peek(&monitor,&evt));
    assert(!s3_tg_deliver_pending(&monitor,post,&f,token,chat,&buffers));
    assert(f.count==3);
    for(size_t i=0;i<sizeof(buffers);++i)
        assert(((unsigned char *)&buffers)[i]==0);
    puts("TG_M1_FAIL_CLOSED_ACK_ORACLE_PASS");
}

static void test_deterministic_malformed_inputs(void)
{
    char input[512];
    unsigned seed=0x9e3779b9U;
    for(unsigned n=0;n<4000U;++n) {
        const size_t len=1U+(n%sizeof(input));
        for(size_t i=0;i<len;++i) {
            seed=seed*1664525U+1013904223U;
            input[i]=(char)(seed>>24);
        }
        (void)s3_tg_response_ok(input,len,-100123);
    }
    puts("TG_MALFORMED_FUZZ_4000_PASS");
}

int main(void)
{
    test_deterministic_malformed_inputs();
    test_envelope();
    test_chat_token();
    test_build();
    test_ack();
    puts("TG_CODEC_ACK_HOST_PASS");
    return 0;
}
