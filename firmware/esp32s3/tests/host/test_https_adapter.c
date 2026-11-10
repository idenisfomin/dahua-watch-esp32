#include "dahua_rpc2_https.h"
#include "esp_http_client.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {VALID, STATUS401, REDIRECT, OVERSIZE_HEADER, OVERSIZE_STREAM,
      TRUNCATED, OPEN_FAIL, WRITE_FAIL, READ_FAIL, EMPTY_BODY, DEADLINE};
static int scenario,init_count,close_count,cleanup_count;
static int64_t clock_us;
static const char *response_body="{\"id\":1}";
typedef struct {
    esp_http_client_config_t cfg;
    size_t offset;
    size_t bytes_written;
    size_t expected_write;
} fake_t;
int64_t esp_timer_get_time(void) {return clock_us;}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg)
{
    ++init_count;
    assert(!strncmp(cfg->url,"https://",8));
    assert(!strcmp(cfg->cert_pem,"-----BEGIN CERTIFICATE-----\nMOCK ONLY"));
    assert(cfg->method==HTTP_METHOD_POST && cfg->timeout_ms==5000);
    assert(cfg->disable_auto_redirect && cfg->max_authorization_retries==-1);
    assert(!cfg->skip_cert_common_name_check);
    fake_t *h=calloc(1,sizeof(*h));assert(h);
    h->cfg=*cfg;
    return h;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t h,const char *key,const char *val)
{
    assert(h && !strcmp(key,"Content-Type") && !strcmp(val,"application/json"));
    return ESP_OK;
}
esp_err_t esp_http_client_open(esp_http_client_handle_t v,int n)
{
    fake_t *h=v;assert(h && n>0);h->expected_write=(size_t)n;
    return scenario==OPEN_FAIL?ESP_FAIL:ESP_OK;
}
int esp_http_client_write(esp_http_client_handle_t v,const char *req,int len)
{
    fake_t *h=v;assert(h&&req&&len>0);
    if (scenario==WRITE_FAIL) return -1;
    int written=len;
    if (written>1 && h->bytes_written==0U) written/=2; /* short writes */
    h->bytes_written+=(size_t)written;
    return written;
}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t v)
{
    fake_t *h=v;assert(h && h->bytes_written==h->expected_write);
    if (scenario==OVERSIZE_HEADER) return 100000;
    if (scenario==OVERSIZE_STREAM) return 0;
    return 8;
}
int esp_http_client_get_status_code(esp_http_client_handle_t v)
{
    assert(v);
    return scenario==STATUS401?401:scenario==REDIRECT?302:200;
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t v)
{
    fake_t *h=v;assert(h);
    if (scenario==TRUNCATED) return false;
    if (scenario==OVERSIZE_STREAM) return h->offset>=18U;
    if (scenario==EMPTY_BODY) return true;
    return h->offset>=8U;
}
int esp_http_client_read(esp_http_client_handle_t v,char *buffer,int length)
{
    fake_t *h=v;assert(h&&buffer&&length>0);
    if (scenario==READ_FAIL) return -1;
    if (scenario==DEADLINE) clock_us=30000000;
    size_t remaining=(scenario==OVERSIZE_STREAM?18U:8U)-h->offset;
    if (!remaining) return 0;
    int n=remaining<(size_t)length?(int)remaining:length;
    const char *data=scenario==OVERSIZE_STREAM?"123456789123456789":response_body;
    memcpy(buffer,data+h->offset,(size_t)n);
    h->offset+=(size_t)n;
    return n;
}
esp_err_t esp_http_client_close(esp_http_client_handle_t v)
{
    assert(v);++close_count;return ESP_OK;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t v)
{
    assert(v);++cleanup_count;free(v);return ESP_OK;
}
static void test_case(int which,bool expected)
{
    scenario=which;clock_us=0;
    dahua_rpc2_https_config_t c={
        .host="nvr-lab.example",.port=8443,
        .ca_pem="-----BEGIN CERTIFICATE-----\nMOCK ONLY"};
    char output[16];memset(output,'X',sizeof(output));
    size_t n=555;
    bool ok=dahua_rpc2_https_send(&c,true,"{}",2,output,sizeof(output),&n);
    if (ok!=expected) fprintf(stderr,"CASE %d: unexpected result\n",which);
    assert(ok==expected && n==(expected?8U:0U));
    assert(close_count==cleanup_count&&cleanup_count==init_count);
    if (expected) assert(!memcmp(output,"{\"id\":1}",8));
}
int main(void)
{
    dahua_rpc2_https_config_t cfg={.host="lab.example",.port=443};
    size_t got=10;
    char out[16]={0};
    assert(!dahua_rpc2_https_send(&cfg,true,"{}",2,out,sizeof(out),&got));
    assert(got==0 && init_count==0);
    cfg.ca_pem="-----BEGIN CERTIFICATE-----\nMOCK ONLY";
    cfg.host="bad/path";
    assert(!dahua_rpc2_https_send(&cfg,true,"{}",2,out,sizeof(out),&got));
    cfg.host="lab.example";cfg.port=0;
    assert(!dahua_rpc2_https_send(&cfg,true,"{}",2,out,sizeof(out),&got));
    puts("HTTPS_REQUIRES_CA_HOST_VALIDATION_PASS");
    test_case(VALID,true);
    test_case(STATUS401,false);
    test_case(REDIRECT,false);
    test_case(OVERSIZE_HEADER,false);
    test_case(OVERSIZE_STREAM,false);
    test_case(TRUNCATED,false);
    test_case(OPEN_FAIL,false);
    test_case(WRITE_FAIL,false);
    test_case(READ_FAIL,false);
    test_case(EMPTY_BODY,false);
    test_case(DEADLINE,false);
    puts("HTTPS_MOCK_FAILURE_INJECTION_PASS");
}
