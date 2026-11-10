#include "s3_telegram_https.h"
#include "s3_telegram_delivery.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_timer.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ESP-IDF v5.5.6 HTTP_CLIENT logs the full request line at DEBUG,
 * including Telegram's secret token in /bot<TOKEN>/sendMessage.
 * Refuse compiling the sender if SDK DEBUG/VERBOSE logs can be enabled.
 * This is defense in depth; network and physical logging still need HIL review.
 */
#if defined(CONFIG_LOG_MAXIMUM_LEVEL) && CONFIG_LOG_MAXIMUM_LEVEL > 3
#error "S3 Telegram sender prohibits ESP-IDF SDK DEBUG/VERBOSE logging"
#endif

#define S3_TG_IO_TIMEOUT_MS 5000
#define S3_TG_TOTAL_US INT64_C(15000000)

static void wipe(void *mem, size_t length)
{
    volatile unsigned char *p=mem;
    while(length--) *p++=0;
}

static bool deadline_ok(int64_t start)
{
    const int64_t elapsed=esp_timer_get_time()-start;
    return elapsed>=0 && elapsed<=S3_TG_TOTAL_US;
}

bool s3_tg_https_post(void *unused, const char *token,
                      const char *json, size_t json_len,
                      char *response, size_t capacity, size_t *response_len)
{
    (void)unused;
    if (!response_len) return false;
    *response_len=0U;
    if (!response || capacity==0U || capacity>S3_TG_RESPONSE_CAP ||
        !s3_tg_valid_token(token) || !json || !json_len ||
        json_len>=S3_TG_REQUEST_CAP) return false;

    /* Fixed trusted host, no user-supplied URI or redirect target. */
    char path[S3_TG_TOKEN_MAX_BYTES+20U];
    const int path_n=snprintf(path,sizeof(path),"/bot%s/sendMessage",token);
    if (path_n<=0 || (size_t)path_n>=sizeof(path)) {
        wipe(path,sizeof(path));
        return false;
    }

    /* CRT bundle is compiled into this pinned ESP-IDF target. */
    const esp_http_client_config_t cfg={
        .host="api.telegram.org",
        .port=443,
        .path=path,
        .transport_type=HTTP_TRANSPORT_OVER_SSL,
        .method=HTTP_METHOD_POST,
        .timeout_ms=S3_TG_IO_TIMEOUT_MS,
        .disable_auto_redirect=true,
        .max_authorization_retries=-1,
        .crt_bundle_attach=esp_crt_bundle_attach,
        .skip_cert_common_name_check=false,
        .keep_alive_enable=false,
        .buffer_size=1024,
        .buffer_size_tx=1024,
    };
    esp_http_client_handle_t client=esp_http_client_init(&cfg);
    if(!client) {
        wipe(path,sizeof(path));
        return false;
    }
    bool ok=false;
    size_t used=0;
    const int64_t start=esp_timer_get_time();
    if (esp_http_client_set_header(client,"Content-Type","application/json")!=ESP_OK ||
        !deadline_ok(start) ||
        esp_http_client_open(client,(int)json_len)!=ESP_OK) goto cleanup;

    size_t sent=0U;
    while(sent<json_len && deadline_ok(start)) {
        const int wrote=esp_http_client_write(
            client,json+sent,(int)(json_len-sent));
        if (wrote<=0 || (size_t)wrote>json_len-sent) goto cleanup;
        sent+=(size_t)wrote;
    }
    if(sent!=json_len || !deadline_ok(start)) goto cleanup;

    const int64_t declared=esp_http_client_fetch_headers(client);
    if(declared<0 || declared>(int64_t)capacity ||
       !deadline_ok(start) ||
       esp_http_client_get_status_code(client)!=200) goto cleanup;

    while(deadline_ok(start)) {
        if(esp_http_client_is_complete_data_received(client)) {
            ok=used>0U;
            break;
        }
        if(used>=capacity) break;
        const size_t left=capacity-used;
        const int n=esp_http_client_read(client,response+used,
                                         (int)(left>512U?512U:left));
        if(n==0 && esp_http_client_is_complete_data_received(client)) {
            ok=used>0U;
            break;
        }
        if(n<=0 || (size_t)n>left) break;
        used+=(size_t)n;
    }
    if(!deadline_ok(start) ||
       !esp_http_client_is_complete_data_received(client)) ok=false;
cleanup:
    (void)esp_http_client_close(client);
    (void)esp_http_client_cleanup(client);
    wipe(path,sizeof(path));
    if(ok) *response_len=used;
    else wipe(response,used);
    return ok;
}
