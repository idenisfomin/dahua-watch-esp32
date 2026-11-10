#include "s3_tg_owner_service_espidf.h"

#include <string.h>

#include "s3_tg_updates_https.h"
#include "s3_telegram_https.h"
#include "s3_telegram_delivery.h"

static bool admitted(void *context,uint64_t *epoch)
{
    s3_tg_service_t *service=context;
    if (!service->ready || !service->config.network_epoch ||
        s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
    return service->config.network_epoch(service->config.network_context,epoch);
}
static bool fetch(void *context,const char *token,uint64_t cursor,
                  char *response,size_t capacity,size_t *length)
{
    s3_tg_service_t *service=context;
    if (!service->ready || s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
    return s3_tg_updates_https_get(token,cursor,response,capacity,length);
}
static bool post(void *context,const char *token,const char *payload,
                 size_t bytes,char *response,size_t capacity,size_t *length)
{
    s3_tg_service_t *service=context;
    if (!service->ready || s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
    return s3_tg_https_post(NULL,token,payload,bytes,
                            response,capacity,length);
}
static bool load(void *context,uint64_t *update_id)
{
    s3_tg_service_t *service=context;
    if (!service->ready || s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
    return s3_tg_secure_cursor_read(&service->config.cursor_binding,
                                    update_id)==ESP_OK;
}
static bool commit(void *context,uint64_t update_id)
{
    s3_tg_service_t *service=context;
    if (!service->ready || s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
    return s3_tg_secure_cursor_commit(&service->config.cursor_binding,
                                      update_id)==ESP_OK;
}
static bool view(void *context,s3_tg_command_view_t *out)
{
    s3_tg_service_t *service=context;
    if (!service->ready || !service->config.read_view) return false;
    return service->config.read_view(service->config.view_context,out);
}
static bool pause(void *context)
{
    s3_tg_service_t *service=context;
    if (!service->ready || !service->config.durable_pause ||
        s3_tg_secure_cursor_preflight()!=ESP_OK) return false;
    return service->config.durable_pause(service->config.pause_context);
}

esp_err_t s3_tg_service_prepare(s3_tg_service_t *service,
                                 const s3_tg_service_config_t *config,
                                 s3_tg_owner_workspace_t *workspace)
{
    if (!service) return ESP_ERR_INVALID_ARG;
    memset(service,0,sizeof(*service));
    if (!config || !workspace || !config->network_epoch ||
        !config->read_view || !config->volatile_bot_token ||
        !config->volatile_private_chat_id ||
        config->owner.owner_user_id!=config->cursor_binding.owner_user_id ||
        config->owner.owner_private_chat_id!=
                                  config->cursor_binding.owner_private_chat_id ||
        config->cursor_binding.provisioning_generation==0U ||
        !s3_tg_valid_token(config->volatile_bot_token))
        return ESP_ERR_INVALID_ARG;

    /* No plaintext fallback and no on-device key provisioning. */
    esp_err_t rc=s3_tg_secure_cursor_preflight();
    if (rc!=ESP_OK) return rc;
    uint64_t persisted=0U;
    rc=s3_tg_secure_cursor_read(&config->cursor_binding,&persisted);
    if (rc!=ESP_OK) return rc;
    if (persisted==0U || persisted>S3_TG_OWNER_MAX_CURSOR)
        return ESP_ERR_INVALID_STATE;

    service->config=*config;
    service->workspace=workspace;
    service->ready=true;
    const s3_tg_owner_config_t injected={
        .network=admitted,.fetch=fetch,.post=post,
        .read_cursor=load,.commit_cursor=commit,
        .read_view=view,.durable_pause=pause,
        .context=service,.owner=config->owner,
        .token=config->volatile_bot_token,
        .chat_id=config->volatile_private_chat_id,
    };
    if (!s3_tg_owner_loop_init(&service->owner,&injected,workspace)) {
        s3_tg_service_stop(service);
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

s3_tg_owner_result_t s3_tg_service_poll_once(s3_tg_service_t *service,
                                               uint64_t monotonic_ms)
{
    if (!service || !service->ready) return S3_TG_OWNER_UNCONFIGURED;
    if (s3_tg_secure_cursor_preflight()!=ESP_OK) {
        s3_tg_service_stop(service);
        return S3_TG_OWNER_FAULT;
    }
    return s3_tg_owner_loop_tick(&service->owner,monotonic_ms);
}
void s3_tg_service_stop(s3_tg_service_t *service)
{
    if (!service) return;
    s3_tg_owner_loop_fault(&service->owner);
    memset(service,0,sizeof(*service));
}
