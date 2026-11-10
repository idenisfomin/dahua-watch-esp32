#include "s3_tg_updates_https.h"

#include "s3_tg_commands.h"
#include "s3_telegram_delivery.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_timer.h"

#include <stdint.h>
#include <stdio.h>

/* Bot token is part of the request URI, including for GET. SDK may log the
 * full URI at DEBUG. Refuse unsafe logging modes, as in s3_telegram_https.c.
 */
#if defined(CONFIG_LOG_MAXIMUM_LEVEL) && CONFIG_LOG_MAXIMUM_LEVEL > 3
#error "Telegram getUpdates prohibits ESP-IDF SDK DEBUG/VERBOSE logging"
#endif

#define UPDATES_TIMEOUT_MS 5000
#define UPDATES_TOTAL_US INT64_C(12000000)
#define UPDATES_PATH_CAP (S3_TG_TOKEN_MAX_BYTES + 150U)

static void wipe(void *ptr,size_t count)
{
    if (!ptr) return;
    volatile unsigned char *p=ptr;
    while (count--) *p++=0U;
}
static bool deadline_ok(int64_t start)
{
    const int64_t delta=esp_timer_get_time()-start;
    return delta>=0 && delta<=UPDATES_TOTAL_US;
}

bool s3_tg_updates_https_get(const char *bot_token,
                             uint64_t last_durable_update_id,
                             char *response,size_t response_capacity,
                             size_t *response_length)
{
    if (response_length) *response_length=0U;
    uint64_t offset=0U;
    if (!response || !response_length || response_capacity==0U ||
        response_capacity>S3_TG_CMD_MAX_JSON ||
        !s3_tg_valid_token(bot_token) ||
        !s3_tg_commands_next_offset(last_durable_update_id,&offset))
        return false;

    char path[UPDATES_PATH_CAP]={0};
    const int written=snprintf(path,sizeof(path),
         "/bot%s/getUpdates?offset=%llu&limit=4&timeout=0"
         "&allowed_updates=%%5B%%22message%%22%%5D",
         bot_token,(unsigned long long)offset);
    if (written<=0 || (size_t)written>=sizeof(path)) {
        wipe(path,sizeof(path));
        return false;
    }

    const esp_http_client_config_t cfg={
        .host="api.telegram.org",
        .port=443,
        .path=path,
        .transport_type=HTTP_TRANSPORT_OVER_SSL,
        .method=HTTP_METHOD_GET,
        .timeout_ms=UPDATES_TIMEOUT_MS,
        .disable_auto_redirect=true,
        .max_authorization_retries=-1,
        .crt_bundle_attach=esp_crt_bundle_attach,
        .skip_cert_common_name_check=false,
        .keep_alive_enable=false,
        .buffer_size=1024,
        .buffer_size_tx=512,
    };
    esp_http_client_handle_t client=esp_http_client_init(&cfg);
    if (!client) {
        wipe(path,sizeof(path));
        return false;
    }
    size_t used=0U;
    bool ok=false;
    const int64_t start=esp_timer_get_time();
    if (!deadline_ok(start) || esp_http_client_open(client,0)!=ESP_OK)
        goto cleanup;
    const int64_t declared=esp_http_client_fetch_headers(client);
    if (declared<0 || declared>(int64_t)response_capacity ||
        !deadline_ok(start) ||
        esp_http_client_get_status_code(client)!=200) goto cleanup;

    while (deadline_ok(start)) {
        if (esp_http_client_is_complete_data_received(client)) {
            ok=used>0U;
            break;
        }
        if (used==response_capacity) break;
        const size_t remaining=response_capacity-used;
        const int chunk=(int)(remaining>512U?512U:remaining);
        const int n=esp_http_client_read(client,response+used,chunk);
        if (n==0 && esp_http_client_is_complete_data_received(client)) {
            ok=used>0U;
            break;
        }
        if (n<=0 || n>chunk) break;
        used+=(size_t)n;
    }
    if (!deadline_ok(start) ||
        !esp_http_client_is_complete_data_received(client) ||
        (declared>0 && (uint64_t)declared!=(uint64_t)used))
        ok=false;

cleanup:
    (void)esp_http_client_close(client);
    (void)esp_http_client_cleanup(client);
    wipe(path,sizeof(path));
    if (ok) *response_length=used;
    else wipe(response,used);
    return ok;
}
