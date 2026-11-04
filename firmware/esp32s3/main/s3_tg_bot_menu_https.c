#include "s3_tg_bot_menu_https.h"

#include "s3_tg_bot_menu.h"
#include "s3_telegram_delivery.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_timer.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(CONFIG_LOG_MAXIMUM_LEVEL) && CONFIG_LOG_MAXIMUM_LEVEL > 3
#error "Telegram menu prohibits ESP-IDF SDK DEBUG/VERBOSE logging"
#endif

#define TG_MENU_TIMEOUT_MS 5000
#define TG_MENU_DEADLINE_US INT64_C(12000000)

static void wipe(void *addr,size_t n)
{
    volatile unsigned char *p=addr;
    while(n--) *p++=0U;
}
static bool deadline_ok(int64_t since)
{
    const int64_t d=esp_timer_get_time()-since;
    return d>=0 && d<=TG_MENU_DEADLINE_US;
}
bool s3_tg_bot_menu_https_post(void *unused,const char *token,
                               const char *json,size_t json_len,
                               char *reply,size_t cap,size_t *reply_len)
{
    (void)unused;
    if (reply_len) *reply_len=0U;
    if (!reply_len || !reply || !json ||
        json_len==0U || json_len>S3_TG_MENU_REQUEST_CAP ||
        cap==0U || cap>S3_TG_MENU_RESPONSE_CAP ||
        !s3_tg_valid_token(token)) return false;

    char path[S3_TG_TOKEN_MAX_BYTES+24U]={0};
    const int n=snprintf(path,sizeof(path),"/bot%s/setMyCommands",token);
    if (n<=0 || (size_t)n>=sizeof(path)) {
        wipe(path,sizeof(path));
        return false;
    }
    const esp_http_client_config_t config={
        .host="api.telegram.org",
        .port=443,
        .path=path,
        .transport_type=HTTP_TRANSPORT_OVER_SSL,
        .method=HTTP_METHOD_POST,
        .timeout_ms=TG_MENU_TIMEOUT_MS,
        .disable_auto_redirect=true,
        .max_authorization_retries=-1,
        .crt_bundle_attach=esp_crt_bundle_attach,
        .skip_cert_common_name_check=false,
        .keep_alive_enable=false,
        .buffer_size=1024,
        .buffer_size_tx=1024,
    };
    esp_http_client_handle_t client=esp_http_client_init(&config);
    if (!client) {
        wipe(path,sizeof(path));
        return false;
    }
    bool result=false;
    size_t received=0U;
    const int64_t started=esp_timer_get_time();
    if (esp_http_client_set_header(client,"Content-Type",
                                   "application/json")!=ESP_OK ||
        !deadline_ok(started) ||
        esp_http_client_open(client,(int)json_len)!=ESP_OK) goto finish;

    size_t written=0U;
    while(written<json_len && deadline_ok(started)) {
        const int sent=esp_http_client_write(
            client,json+written,(int)(json_len-written));
        if (sent<=0 || (size_t)sent>json_len-written) goto finish;
        written+=(size_t)sent;
    }
    if(written!=json_len || !deadline_ok(started)) goto finish;
    const int64_t expected=esp_http_client_fetch_headers(client);
    if (expected<0 || expected>(int64_t)cap ||
        !deadline_ok(started) ||
        esp_http_client_get_status_code(client)!=200) goto finish;

    while(deadline_ok(started)) {
        if (esp_http_client_is_complete_data_received(client)) {
            result=received>0U;
            break;
        }
        if(received>=cap) break;
        const size_t left=cap-received;
        const int request=(int)(left>256U?256U:left);
        const int got=esp_http_client_read(client,reply+received,request);
        if(got==0 && esp_http_client_is_complete_data_received(client)) {
            result=received>0U;
            break;
        }
        if(got<=0 || got>request) break;
        received+=(size_t)got;
    }
    if(!deadline_ok(started) ||
       !esp_http_client_is_complete_data_received(client) ||
       (expected>0 && (size_t)expected!=received)) result=false;

finish:
    (void)esp_http_client_close(client);
    (void)esp_http_client_cleanup(client);
    wipe(path,sizeof(path));
    if(result) *reply_len=received;
    else wipe(reply,received);
    return result;
}
