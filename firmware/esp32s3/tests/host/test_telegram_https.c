#include "s3_telegram_https.h"
#include "esp_http_client.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    GOOD, STATUS401, REDIRECT, RATE429, STATUS500, BIG_HEADER,
    BIG_STREAM, TRUNCATE, OPEN_FAIL, WRITE_FAIL, READ_FAIL,
    EMPTY, DEADLINE, HEADER_FAIL, INIT_FAIL
} scenario_t;
static scenario_t scenario;
static unsigned init_count,close_count,cleanup_count;
static int64_t clock_us;
static const char valid_response[]=
    "{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":-100123}}}";
static const char token[]="12345:MOCK_ONLY";
typedef struct {
    size_t offset;
    size_t expected;
    size_t written;
} fake_t;

int64_t esp_timer_get_time(void) {return clock_us;}
esp_err_t esp_crt_bundle_attach(void *context) {(void)context;return ESP_OK;}

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg)
{
    assert(cfg);
    assert(strcmp(cfg->host,"api.telegram.org")==0 && cfg->port==443);
    assert(strcmp(cfg->path,"/bot12345:MOCK_ONLY/sendMessage")==0);
    assert(cfg->transport_type==HTTP_TRANSPORT_OVER_SSL);
    assert(cfg->method==HTTP_METHOD_POST);
    assert(cfg->timeout_ms==5000);
    assert(cfg->disable_auto_redirect && cfg->max_authorization_retries==-1);
    assert(!cfg->skip_cert_common_name_check);
    assert(!cfg->keep_alive_enable);
    assert(cfg->crt_bundle_attach==esp_crt_bundle_attach);
    if(scenario==INIT_FAIL) return NULL;
    fake_t *f=calloc(1,sizeof(*f));assert(f);
    ++init_count;
    return f;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t h,
                                     const char *key,const char *val)
{
    assert(h);
    assert(strcmp(key,"Content-Type")==0);
    assert(strcmp(val,"application/json")==0);
    return scenario==HEADER_FAIL?ESP_FAIL:ESP_OK;
}
esp_err_t esp_http_client_open(esp_http_client_handle_t p,int request_len)
{
    fake_t *f=p;
    assert(f && request_len>0 && request_len<3200);
    f->expected=(size_t)request_len;
    return scenario==OPEN_FAIL?ESP_FAIL:ESP_OK;
}
int esp_http_client_write(esp_http_client_handle_t p,const char *request,int len)
{
    fake_t *f=p;
    assert(f && request && len>0);
    if(scenario==WRITE_FAIL) return -1;
    int part=len;
    if(part>1 && !f->written) part/=2;
    f->written+=(size_t)part;
    return part;
}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t p)
{
    fake_t *f=p;
    assert(f && f->written==f->expected);
    if(scenario==BIG_HEADER) return 10000;
    if(scenario==BIG_STREAM) return 0; /* misleading / chunked */
    return sizeof(valid_response)-1U;
}
int esp_http_client_get_status_code(esp_http_client_handle_t p)
{
    assert(p);
    switch(scenario) {
        case STATUS401: return 401;
        case REDIRECT: return 302;
        case RATE429: return 429;
        case STATUS500: return 500;
        default:return 200;
    }
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t p)
{
    fake_t *f=p;assert(f);
    if(scenario==TRUNCATE) return false;
    if(scenario==EMPTY) return true;
    return f->offset>=
          (scenario==BIG_STREAM?200U:sizeof(valid_response)-1U);
}
int esp_http_client_read(esp_http_client_handle_t p,char *out,int n)
{
    fake_t *f=p;assert(f && out && n>0);
    if(scenario==READ_FAIL) return -1;
    if(scenario==DEADLINE) clock_us=INT64_C(16000000);
    const size_t total=scenario==BIG_STREAM?200U:sizeof(valid_response)-1U;
    const size_t remaining=total-f->offset;
    const size_t length=remaining<(size_t)n?remaining:(size_t)n;
    if(!length) return 0;
    if(scenario==BIG_STREAM) memset(out,'Z',length);
    else memcpy(out,valid_response+f->offset,length);
    f->offset+=length;
    return (int)length;
}
esp_err_t esp_http_client_close(esp_http_client_handle_t p)
{
    assert(p);++close_count;return ESP_OK;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t p)
{
    assert(p);++cleanup_count;free(p);return ESP_OK;
}

static void run(scenario_t type,bool expected,size_t cap)
{
    scenario=type;
    clock_us=0;
    char reply[1536];
    memset(reply,'Q',sizeof(reply));
    size_t n=1000;
    const bool got=s3_tg_https_post(NULL,token,"{\"a\":1}",7,
                                    reply,cap,&n);
    if(got!=expected) fprintf(stderr,"HTTPS mock case %d failed\n",(int)type);
    assert(got==expected);
    assert(n==(expected?sizeof(valid_response)-1U:0U));
    if(expected)
        assert(memcmp(reply,valid_response,n)==0);
    assert(init_count==close_count && close_count==cleanup_count);
}
int main(void)
{
    char buffer[128]={0};
    size_t count=15;
    assert(!s3_tg_https_post(NULL,"bad/token","{}",2,buffer,sizeof(buffer),&count));
    assert(count==0 && init_count==0);
    assert(!s3_tg_https_post(NULL,token,"{}",2,buffer,sizeof(buffer),NULL));
    assert(init_count==0);
    run(GOOD,true,sizeof(buffer));
    run(STATUS401,false,sizeof(buffer));
    run(REDIRECT,false,sizeof(buffer));
    run(RATE429,false,sizeof(buffer));
    run(STATUS500,false,sizeof(buffer));
    run(BIG_HEADER,false,sizeof(buffer));
    run(BIG_STREAM,false,64); /* capacity smaller than stream */
    run(TRUNCATE,false,sizeof(buffer));
    run(OPEN_FAIL,false,sizeof(buffer));
    run(WRITE_FAIL,false,sizeof(buffer));
    run(READ_FAIL,false,sizeof(buffer));
    run(EMPTY,false,sizeof(buffer));
    run(DEADLINE,false,sizeof(buffer));
    run(HEADER_FAIL,false,sizeof(buffer));
    run(INIT_FAIL,false,sizeof(buffer));
    puts("S3_TG_HTTPS_MOCK_TLS_HTTP_FAILURE_INJECTION_PASS");
    return 0;
}
