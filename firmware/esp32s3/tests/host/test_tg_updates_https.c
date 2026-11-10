#include "s3_tg_updates_https.h"
#include "esp_http_client.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef enum {
    GOOD, STATUS401, REDIRECT, RATE429, STATUS500,
    BIG_HEADER, BIG_STREAM, TRUNCATE, OPEN_FAIL,
    READ_FAIL, EMPTY, DEADLINE, INIT_FAIL, WRONG_DECLARED
} scenario_t;
static scenario_t scenario;
static int64_t clock_us;
static unsigned init_count,close_count,cleanup_count;
static const char reply[]="{\"ok\":true,\"result\":[]}";
static const char token[]="12345:MOCK_ONLY";

typedef struct {
    size_t offset;
} fake_t;

int64_t esp_timer_get_time(void) {return clock_us;}
esp_err_t esp_crt_bundle_attach(void *p) {(void)p;return ESP_OK;}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg)
{
    assert(cfg!=NULL);
    assert(strcmp(cfg->host,"api.telegram.org")==0 && cfg->port==443);
    assert(strcmp(cfg->path,
       "/bot12345:MOCK_ONLY/getUpdates?offset=12&limit=4&timeout=0"
       "&allowed_updates=%5B%22message%22%5D")==0);
    assert(cfg->transport_type==HTTP_TRANSPORT_OVER_SSL);
    assert(cfg->method==HTTP_METHOD_GET);
    assert(cfg->timeout_ms==5000);
    assert(cfg->disable_auto_redirect && cfg->max_authorization_retries==-1);
    assert(cfg->crt_bundle_attach==esp_crt_bundle_attach);
    assert(!cfg->skip_cert_common_name_check);
    assert(!cfg->keep_alive_enable);
    if(scenario==INIT_FAIL) return NULL;
    fake_t *f=calloc(1,sizeof(*f));assert(f);
    ++init_count;
    return f;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t h,
                                     const char *k,const char *v)
{
    (void)h;(void)k;(void)v;assert(0 && "unexpected header");
    return ESP_FAIL;
}
esp_err_t esp_http_client_open(esp_http_client_handle_t h,int len)
{
    assert(h && len==0);
    return scenario==OPEN_FAIL?ESP_FAIL:ESP_OK;
}
int esp_http_client_write(esp_http_client_handle_t h,const char *s,int len)
{
    (void)h;(void)s;(void)len;
    assert(0 && "unexpected GET body");
    return -1;
}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h)
{
    assert(h);
    if(scenario==BIG_HEADER) return 9000;
    if(scenario==BIG_STREAM) return 0; /* simulated chunked */
    if(scenario==WRONG_DECLARED) return (int64_t)sizeof(reply)+1;
    return (int64_t)sizeof(reply)-1;
}
int esp_http_client_get_status_code(esp_http_client_handle_t h)
{
    assert(h);
    switch(scenario) {
    case STATUS401:return 401;
    case REDIRECT:return 302;
    case RATE429:return 429;
    case STATUS500:return 500;
    default:return 200;
    }
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t h)
{
    fake_t *f=h;assert(f);
    if(scenario==TRUNCATE) return false;
    if(scenario==EMPTY) return true;
    const size_t total=scenario==BIG_STREAM?128U:sizeof(reply)-1U;
    return f->offset>=total;
}
int esp_http_client_read(esp_http_client_handle_t h,char *dst,int len)
{
    fake_t *f=h;assert(f && dst && len>0);
    if(scenario==READ_FAIL) return -1;
    if(scenario==DEADLINE) clock_us=INT64_C(13000000);
    const size_t total=scenario==BIG_STREAM?128U:sizeof(reply)-1U;
    const size_t left=total-f->offset;
    const size_t count=left<(size_t)len?left:(size_t)len;
    if(!count) return 0;
    if(scenario==BIG_STREAM) memset(dst,'X',count);
    else memcpy(dst,reply+f->offset,count);
    f->offset+=count;
    return (int)count;
}
esp_err_t esp_http_client_close(esp_http_client_handle_t h)
{
    assert(h);++close_count;return ESP_OK;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h)
{
    assert(h);++cleanup_count;free(h);return ESP_OK;
}
static void attempt(scenario_t mode,bool expected,size_t capacity)
{
    scenario=mode;clock_us=0;
    char bytes[128];
    memset(bytes,'Z',sizeof(bytes));
    size_t n=999;
    const bool result=s3_tg_updates_https_get(token,11,bytes,capacity,&n);
    if(result!=expected)
        fprintf(stderr,"getUpdates scenario=%d got=%d expected=%d\n",
                (int)mode,result,expected);
    assert(result==expected);
    assert(n==(expected?sizeof(reply)-1U:0U));
    if(expected)assert(memcmp(bytes,reply,n)==0);
    if(mode==TRUNCATE || mode==DEADLINE ||
       mode==WRONG_DECLARED || mode==BIG_STREAM)
        assert(bytes[0]=='\0'); /* partial received content wiped */
    assert(init_count==close_count && close_count==cleanup_count);
}
int main(void)
{
    char bytes[128];
    size_t len=42;
    assert(!s3_tg_updates_https_get("bad/token",11,bytes,sizeof(bytes),&len));
    assert(len==0 && init_count==0);
    assert(!s3_tg_updates_https_get(token,0,bytes,sizeof(bytes),&len));
    assert(len==0 && init_count==0);
    assert(!s3_tg_updates_https_get(token,UINT64_MAX,bytes,sizeof(bytes),&len));
    assert(len==0 && init_count==0);
    assert(!s3_tg_updates_https_get(token,11,NULL,sizeof(bytes),&len));
    assert(len==0 && init_count==0);
    assert(!s3_tg_updates_https_get(token,11,bytes,sizeof(bytes),NULL));
    assert(init_count==0);
    assert(!s3_tg_updates_https_get(token,11,bytes,0,&len));
    assert(len==0 && init_count==0);
    puts("TG11_PRENETWORK_REJECTION_PASS");

    attempt(GOOD,true,sizeof(bytes));
    attempt(STATUS401,false,sizeof(bytes));
    attempt(REDIRECT,false,sizeof(bytes));
    attempt(RATE429,false,sizeof(bytes));
    attempt(STATUS500,false,sizeof(bytes));
    attempt(BIG_HEADER,false,sizeof(bytes));
    attempt(BIG_STREAM,false,40);
    attempt(TRUNCATE,false,sizeof(bytes));
    attempt(OPEN_FAIL,false,sizeof(bytes));
    attempt(READ_FAIL,false,sizeof(bytes));
    attempt(EMPTY,false,sizeof(bytes));
    attempt(DEADLINE,false,sizeof(bytes));
    attempt(INIT_FAIL,false,sizeof(bytes));
    attempt(WRONG_DECLARED,false,sizeof(bytes));
    puts("TG10_HTTPS_GET_FAULT_MATRIX_PASS");
    puts("S3_TGCM1_HTTPS_ADAPTER_ORACLE_PASS");
}
