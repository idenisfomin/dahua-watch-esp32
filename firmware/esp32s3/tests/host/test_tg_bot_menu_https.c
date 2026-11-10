#include "s3_tg_bot_menu.h"
#include "s3_tg_bot_menu_https.h"
#include "esp_http_client.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    GOOD, STATUS401, REDIRECT, RATE429, STATUS500,
    HUGE_HEADER, TRUNCATE, OPEN_FAIL, WRITE_FAIL, READ_FAIL,
    BAD_REPLY, DEADLINE, EMPTY, INIT_FAIL
} scenario_t;
static scenario_t scenario;
static unsigned opens,closes,cleanups;
static int64_t monotonic_us;
typedef struct {size_t expected,written,read;} fake_t;

static const char response_ok[]="{\"ok\":true,\"result\":true}";
static const char response_bad[]="{\"ok\":true,\"result\":false}";

int64_t esp_timer_get_time(void) {return monotonic_us;}
esp_err_t esp_crt_bundle_attach(void *p) {(void)p;return ESP_OK;}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c)
{
    assert(!strcmp(c->host,"api.telegram.org") && c->port==443);
    assert(!strcmp(c->path,"/bot12345:FAKE_ONLY/setMyCommands"));
    assert(c->transport_type==HTTP_TRANSPORT_OVER_SSL);
    assert(c->method==HTTP_METHOD_POST);
    assert(!c->skip_cert_common_name_check && !c->keep_alive_enable);
    assert(c->crt_bundle_attach==esp_crt_bundle_attach);
    assert(c->disable_auto_redirect && c->max_authorization_retries==-1);
    assert(c->timeout_ms==5000);
    if (scenario==INIT_FAIL) return NULL;
    fake_t *f=calloc(1,sizeof(*f));
    assert(f);++opens;return f;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t h,
                                     const char *key,const char *val)
{
    assert(h);
    assert(!strcmp(key,"Content-Type") && !strcmp(val,"application/json"));
    return ESP_OK;
}
esp_err_t esp_http_client_open(esp_http_client_handle_t h,int body_len)
{
    fake_t *f=h;assert(f && body_len>0 && (size_t)body_len<=S3_TG_MENU_REQUEST_CAP);
    f->expected=(size_t)body_len;
    return scenario==OPEN_FAIL?ESP_FAIL:ESP_OK;
}
int esp_http_client_write(esp_http_client_handle_t h,const char *buf,int len)
{
    fake_t *f=h;assert(f && buf && len>0);
    if(scenario==WRITE_FAIL) return -1;
    int part=len>1?len/2:len;
    f->written+=(size_t)part;
    return part;
}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h)
{
    fake_t *f=h;assert(f && f->written==f->expected);
    if(scenario==HUGE_HEADER) return 16384;
    return (int64_t)(scenario==BAD_REPLY ?
       sizeof(response_bad)-1U : sizeof(response_ok)-1U);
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
    const size_t total=scenario==BAD_REPLY?
       sizeof(response_bad)-1U : sizeof(response_ok)-1U;
    return f->read>=total;
}
int esp_http_client_read(esp_http_client_handle_t h,char *out,int len)
{
    fake_t *f=h;assert(f && out && len>0);
    if(scenario==READ_FAIL) return -1;
    if(scenario==DEADLINE) monotonic_us=INT64_C(13000000);
    const char *src=scenario==BAD_REPLY?response_bad:response_ok;
    const size_t total=strlen(src);
    const size_t n=(total-f->read)<(size_t)len?(total-f->read):(size_t)len;
    if(!n) return 0;
    memcpy(out,src+f->read,n);f->read+=n;return (int)n;
}
esp_err_t esp_http_client_close(esp_http_client_handle_t h)
{
    assert(h);++closes;return ESP_OK;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h)
{
    assert(h);++cleanups;free(h);return ESP_OK;
}
static void run(scenario_t mode,bool expect)
{
    scenario=mode;monotonic_us=0;
    const bool got=s3_tg_menu_set_once(s3_tg_bot_menu_https_post,
                                      NULL,"12345:FAKE_ONLY","110001");
    assert(got==expect);
    assert(opens==closes && closes==cleanups);
}
int main(void)
{
    run(GOOD,true);
    run(STATUS401,false);
    run(REDIRECT,false);
    run(RATE429,false);
    run(STATUS500,false);
    run(HUGE_HEADER,false);
    run(TRUNCATE,false);
    run(OPEN_FAIL,false);
    run(WRITE_FAIL,false);
    run(READ_FAIL,false);
    run(BAD_REPLY,false);
    run(DEADLINE,false);
    run(EMPTY,false);
    run(INIT_FAIL,false);
    assert(opens==closes && closes==cleanups);
    puts("T_MENU_HTTPS_TLS_SCOPE_HTTP_NEGATIVE_MATRIX_PASS");
}
