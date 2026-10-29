#include "dahua_rpc2_https.h"

#include <stdio.h>
#include <string.h>

#include "esp_http_client.h"
#include "esp_timer.h"

#define HTTPS_SOCKET_TIMEOUT_MS 5000
#define HTTPS_MAX_TOTAL_US INT64_C(15000000)
#define MAX_HOST_LENGTH 127U
#define HTTPS_URL_CAP 196U
#define MAX_REQUEST_BYTES 1024U
#define READ_CHUNK_SIZE 1024U

static void wipe(void *ptr, size_t n)
{
    volatile unsigned char *s=(volatile unsigned char *)ptr;
    while (n--) *s++=0U;
}

static bool allowed_host(const char *s)
{
    if (!s) return false;
    const size_t n=strnlen(s, MAX_HOST_LENGTH+1U);
    if (!n || n>MAX_HOST_LENGTH) return false;
    if (s[0]=='-' || s[n-1U]=='-' || s[0]=='.' || s[n-1U]=='.') return false;
    for (size_t i=0;i<n;++i) {
        const char c=s[i];
        if (!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
              (c>='0' && c<='9') || c=='.' || c=='-')) return false;
    }
    return true;
}

static bool before_deadline(int64_t start_us)
{
    const int64_t elapsed=esp_timer_get_time()-start_us;
    return elapsed>=0 && elapsed<=HTTPS_MAX_TOTAL_US;
}

bool dahua_rpc2_https_send(void *context, bool login_endpoint,
                          const char *request, size_t request_len,
                          char *response, size_t capacity,
                          size_t *response_len)
{
    if (!response_len) return false;
    *response_len=0U;
    if (!response || capacity==0U) return false;
    const dahua_rpc2_https_config_t *cfg=context;
    if (!cfg || !allowed_host(cfg->host) || cfg->port==0U ||
        !cfg->ca_pem ||
        strncmp(cfg->ca_pem,"-----BEGIN CERTIFICATE-----",27)!=0 ||
        !request || request_len==0U || request_len>MAX_REQUEST_BYTES)
        return false;

    char url[HTTPS_URL_CAP];
    const int n=snprintf(url,sizeof(url),"https://%s:%u%s",
                        cfg->host,(unsigned)cfg->port,
                        login_endpoint?"/RPC2_Login":"/RPC2");
    if (n<=0 || (size_t)n>=sizeof(url)) return false;

    /* Each operation creates a new client: no stale cookies/session reuse.
       HTTPS requires CA validation + matching server hostname. */
    const esp_http_client_config_t options={
        .url=url,
        .method=HTTP_METHOD_POST,
        .timeout_ms=HTTPS_SOCKET_TIMEOUT_MS,
        .disable_auto_redirect=true,
        .max_authorization_retries=-1,
        .cert_pem=cfg->ca_pem,
        .skip_cert_common_name_check=false,
        .buffer_size=1024,
        .buffer_size_tx=1024,
        .keep_alive_enable=false,
    };
    esp_http_client_handle_t client=esp_http_client_init(&options);
    if (!client) return false;

    bool ok=false;
    size_t used=0U;
    const int64_t start=esp_timer_get_time();
    if (esp_http_client_set_header(client,"Content-Type","application/json")!=ESP_OK ||
        !before_deadline(start) ||
        esp_http_client_open(client,(int)request_len)!=ESP_OK) goto cleanup;

    size_t written=0U;
    while (written<request_len && before_deadline(start)) {
        const int part=esp_http_client_write(client,
                             request+written,(int)(request_len-written));
        if (part<=0 || (size_t)part>request_len-written) goto cleanup;
        written+=(size_t)part;
    }
    if (written!=request_len || !before_deadline(start)) goto cleanup;

    const int64_t content_length=esp_http_client_fetch_headers(client);
    if (content_length<0 || !before_deadline(start) ||
        content_length>(int64_t)capacity ||
        esp_http_client_get_status_code(client)!=200) goto cleanup;

    while (before_deadline(start)) {
        if (esp_http_client_is_complete_data_received(client)) {
            ok=used>0U;
            break;
        }
        /* Reject immediately at the configured maximum, without reading
           additional data. A slow sender cannot allocate more than cap. */
        if (used>=capacity) break;
        size_t remaining=capacity-used;
        const int chunk=(int)(remaining>READ_CHUNK_SIZE ? READ_CHUNK_SIZE : remaining);
        const int count=esp_http_client_read(client,response+used,chunk);
        if (count==0 && esp_http_client_is_complete_data_received(client)) {
            ok=used>0U;
            break;
        }
        if (count<=0 || count>chunk) break;
        used+=(size_t)count;
    }
    if (!before_deadline(start) || !esp_http_client_is_complete_data_received(client))
        ok=false;

cleanup:
    (void)esp_http_client_close(client);
    (void)esp_http_client_cleanup(client);
    if (ok) *response_len=used;
    else wipe(response,used);
    return ok;
}
