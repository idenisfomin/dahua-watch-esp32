#include "s3_tg_owner_service_espidf.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static s3_tg_service_t service;
static s3_tg_owner_workspace_t workspace;
static unsigned fetched,sends,commits,pauses,reads;
static bool hw_ready;
static bool is_online;
static bool change_epoch_during_fetch;
static uint64_t epoch,cursor;
static const char *update_json;

esp_err_t s3_tg_secure_cursor_preflight(void)
{
    return hw_ready?ESP_OK:ESP_ERR_NOT_SUPPORTED;
}
esp_err_t s3_tg_secure_cursor_read(const s3_tg_cursor_binding_t *binding,
                                    uint64_t *value)
{
    assert(binding && binding->provisioning_generation==7);
    assert(binding->owner_user_id==110001);
    assert(binding->owner_private_chat_id==110001);
    ++reads;
    *value=cursor;
    return ESP_OK;
}
esp_err_t s3_tg_secure_cursor_commit(const s3_tg_cursor_binding_t *binding,
                                      uint64_t new_id)
{
    assert(binding && new_id>cursor);
    cursor=new_id;++commits;
    return ESP_OK;
}
bool s3_tg_updates_https_get(const char *token,uint64_t previous,
                             char *response,size_t cap,size_t *len)
{
    assert(strcmp(token,"12345:MOCK_ONLY")==0);
    assert(previous==cursor && cap==8192U);
    assert(update_json);
    ++fetched;
    const size_t n=strlen(update_json);
    assert(n<cap);
    memcpy(response,update_json,n);
    *len=n;
    if(change_epoch_during_fetch) ++epoch;
    return true;
}
bool s3_tg_https_post(void *unused,const char *token,const char *json,
                      size_t n,char *reply,size_t cap,size_t *len)
{
    (void)unused;
    assert(strcmp(token,"12345:MOCK_ONLY")==0);
    assert(json && n>0 && strstr(json,"\"chat_id\":110001"));
    ++sends;
    const char ack[]=
        "{\"ok\":true,\"result\":{\"message_id\":42,\"chat\":{\"id\":110001}}}";
    assert(strlen(ack)<cap);
    memcpy(reply,ack,strlen(ack));*len=strlen(ack);
    return true;
}
static bool network(void *ctx,uint64_t *out)
{
    (void)ctx;
    if(!is_online) return false;
    *out=epoch;
    return true;
}
static bool view(void *ctx,s3_tg_command_view_t *out)
{
    (void)ctx;
    *out=(s3_tg_command_view_t){.monitor=S3_TG_MON_DEGRADED};
    return true;
}
static bool pause(void *ctx)
{
    (void)ctx;
    ++pauses;
    return true; /* HOST MOCK only, not a durable pause implementation */
}
static s3_tg_service_config_t cfg(void)
{
    return (s3_tg_service_config_t){
        .owner={110001,110001},
        .cursor_binding={7,110001,110001},
        .volatile_bot_token="12345:MOCK_ONLY",
        .volatile_private_chat_id="110001",
        .network_epoch=network,
        .read_view=view,.durable_pause=pause
    };
}
static void reset(void)
{
    hw_ready=true;is_online=true;
    change_epoch_during_fetch=false;
    epoch=5;cursor=10;
    fetched=sends=commits=pauses=reads=0;
    update_json=
        "{\"ok\":true,\"result\":[{\"update_id\":11,"
        "\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
        "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/status\"}}]}";
}
static void test_gate(void)
{
    reset();hw_ready=false;
    const s3_tg_service_config_t s=cfg();
    assert(s3_tg_service_prepare(&service,&s,&workspace)==ESP_ERR_NOT_SUPPORTED);
    assert(reads==0 && fetched==0 && sends==0 && commits==0);
    assert(s3_tg_service_poll_once(&service,1)==S3_TG_OWNER_UNCONFIGURED);
    reset();
    s3_tg_service_config_t bad=cfg();
    bad.cursor_binding.owner_user_id=100;
    assert(s3_tg_service_prepare(&service,&bad,&workspace)==ESP_ERR_INVALID_ARG);
    assert(reads==0 && fetched==0);
    puts("T33_PLATFORM_HARDWARE_GATES_NO_IO_PASS");
}
static void test_wiring(void)
{
    reset();
    const s3_tg_service_config_t s=cfg();
    assert(s3_tg_service_prepare(&service,&s,&workspace)==ESP_OK);
    assert(reads==1 && fetched==0); /* preparation must not poll */
    assert(s3_tg_service_poll_once(&service,100)==S3_TG_OWNER_PROCESSED);
    assert(cursor==11 && fetched==1 && sends==1 && commits==1);
    s3_tg_service_stop(&service);
    assert(s3_tg_service_poll_once(&service,2100)==S3_TG_OWNER_UNCONFIGURED);
    puts("T34_PLATFORM_OWNER_TO_HTTPS_AND_SECURE_NVS_WIRING_PASS");
}
static void test_epoch_and_pause(void)
{
    reset();
    const s3_tg_service_config_t s=cfg();
    assert(s3_tg_service_prepare(&service,&s,&workspace)==ESP_OK);
    change_epoch_during_fetch=true;
    assert(s3_tg_service_poll_once(&service,100)==S3_TG_OWNER_WAIT);
    assert(cursor==10 && sends==0 && commits==0);
    s3_tg_service_stop(&service);
    reset();update_json=
        "{\"ok\":true,\"result\":[{\"update_id\":11,"
        "\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
        "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/pause\"}}]}";
    s3_tg_service_config_t paused=cfg();
    paused.durable_pause=NULL;
    assert(s3_tg_service_prepare(&service,&paused,&workspace)==ESP_OK);
    assert(s3_tg_service_poll_once(&service,100)==S3_TG_OWNER_FAULT);
    assert(pauses==0 && sends==0 && cursor==10);
    puts("T35_PLATFORM_EPOCH_REVOCATION_PAUSE_GUARD_PASS");
}
int main(void)
{
    test_gate();test_wiring();test_epoch_and_pause();
    reset();
    const s3_tg_service_config_t s=cfg();
    assert(s3_tg_service_prepare(&service,&s,&workspace)==ESP_OK);
    hw_ready=false;
    const unsigned before=reads;
    assert(s3_tg_service_poll_once(&service,1)==S3_TG_OWNER_FAULT);
    assert(reads==before && fetched==0 && sends==0 && pauses==0 && commits==0);
    assert(!service.ready);
    puts("S3_TGCM2_PLATFORM_BRIDGE_HOST_ALL_PASS");
}
