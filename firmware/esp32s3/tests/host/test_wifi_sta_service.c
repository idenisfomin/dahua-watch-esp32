#include "wifi_sta_service.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char mock_wifi_base='w',mock_ip_base='i';
static esp_netif_t netif;
static int64_t clock_us;
static unsigned init_calls,deinit_calls,start_calls,stop_calls,connect_calls,disconnect_calls;
static unsigned config_calls,storage_calls,order,storage_order,config_order,queues_created,queues_deleted;
static unsigned notifications[7];
static bool fail_storage,fail_config,fail_connect,fail_start,fail_disconnect;
static unsigned registration_calls, fail_registration_at;
static unsigned unregistration_calls, fail_unregistration_at;
static bool fail_new, fail_attach, fail_defaults, fail_init, fail_mode;
static bool fail_queue;
static bool fail_stop, fail_clear, fail_dhcp, fail_deinit;
static bool stop_reports_not_started, dhcp_reports_already_stopped;
static bool dhcp_reports_if_not_ready, inject_late_events_during_stop;
static bool netif_live, attached, defaults_live, driver_live, dhcp_stopped;
static unsigned destroy_calls, clear_calls, dhcp_calls;
static wifi_config_t last_cfg;
struct mock_queue {
 unsigned count,head,tail;
 size_t item_size;
 uint8_t data[16][16];
};
typedef struct {
 esp_event_base_t base;
 int32_t id;
 esp_event_handler_t handler;
 void *argument;
 bool active;
} record_t;
static record_t registrations[3];

static void reset_mock(void)
{
 assert(queues_created==queues_deleted);
 memset(notifications,0,sizeof(notifications));
 init_calls=deinit_calls=start_calls=stop_calls=0;
 connect_calls=disconnect_calls=config_calls=storage_calls=0;
 order=storage_order=config_order=0;
 registration_calls=fail_registration_at=0U;
 fail_storage=fail_config=fail_connect=fail_start=false;
 assert(!netif_live && !attached && !defaults_live && !driver_live);
 fail_new=fail_attach=fail_defaults=fail_init=fail_mode=false;
 fail_queue=false;
 fail_stop=fail_clear=fail_dhcp=fail_deinit=false;
 stop_reports_not_started=dhcp_reports_already_stopped=false;
 dhcp_reports_if_not_ready=inject_late_events_during_stop=false;
 unregistration_calls=fail_unregistration_at=0;
 destroy_calls=clear_calls=dhcp_calls=0;
 dhcp_stopped=false;
 clock_us=0;
 memset(&last_cfg,0,sizeof(last_cfg));
}
int64_t esp_timer_get_time(void){return clock_us;}
static void set_time_ms(uint64_t ms){clock_us=(int64_t)(ms*1000U);}

QueueHandle_t xQueueCreate(unsigned count,size_t size)
{
 assert(count==16U && size<=16U);
 if(fail_queue)return NULL;
 struct mock_queue *q=calloc(1,sizeof(*q));
 assert(q);
 q->item_size=size;
 ++queues_created;
 return q;
}
int xQueueSend(QueueHandle_t q,const void *data,unsigned ticks)
{
 assert(q && data && ticks==0);
 if(q->count==16U)return pdFAIL;
 memcpy(q->data[q->tail],data,q->item_size);
 q->tail=(q->tail+1U)%16U;
 ++q->count;
 return pdPASS;
}
int xQueueReceive(QueueHandle_t q,void *data,unsigned ticks)
{
 assert(q && data && ticks==0);
 if(!q->count)return pdFAIL;
 memcpy(data,q->data[q->head],q->item_size);
 q->head=(q->head+1U)%16U;
 --q->count;
 return pdPASS;
}
void vQueueDelete(QueueHandle_t q)
{
 assert(q && !netif_live && !driver_live);
 for(unsigned i=0;i<3U;++i)assert(!registrations[i].active);
 free(q);++queues_deleted;
}

esp_err_t esp_wifi_init(const wifi_init_config_t *c)
{assert(c && c->nvs_enable==0 && attached && defaults_live);++init_calls;
 if(fail_init)return ESP_FAIL; driver_live=true;return ESP_OK;}
esp_err_t esp_wifi_deinit(void)
{assert(driver_live && !attached && !defaults_live && dhcp_stopped);
 ++deinit_calls;if(fail_deinit)return ESP_FAIL;driver_live=false;return ESP_OK;}
esp_err_t esp_wifi_set_storage(int x)
{
 assert(x==WIFI_STORAGE_RAM);
 ++storage_calls;storage_order=++order;
 return fail_storage?ESP_FAIL:ESP_OK;
}
esp_err_t esp_wifi_set_mode(int x){assert(x==WIFI_MODE_STA);return fail_mode?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_set_config(int iface,wifi_config_t *c)
{
 assert(iface==WIFI_IF_STA && c);
 ++config_calls;config_order=++order;
 assert(storage_order>0 && storage_order<config_order);
 assert(c->sta.threshold.authmode==WIFI_AUTH_WPA2_PSK);
 assert(c->sta.pmf_cfg.capable);
 last_cfg=*c;
 return fail_config?ESP_FAIL:ESP_OK;
}
esp_netif_t *esp_netif_new(const esp_netif_config_t *c)
{assert(c && c->dhcp_client && !netif_live);if(fail_new)return NULL;
 netif_live=true;return &netif;}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *p)
{assert(p==&netif && netif_live);attached=true;return fail_attach?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void)
{assert(attached);defaults_live=true;return fail_defaults?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(void *p)
{assert(p==&netif && netif_live && attached);++clear_calls;
 attached=false;defaults_live=false; /* deliberately partial even on failure */
 return fail_clear?ESP_FAIL:ESP_OK;}
esp_err_t esp_netif_dhcpc_stop(esp_netif_t *p)
{assert(p==&netif && netif_live && !attached && !defaults_live);++dhcp_calls;
 if(fail_dhcp)return ESP_FAIL;
 if(dhcp_reports_if_not_ready)return ESP_ERR_ESP_NETIF_IF_NOT_READY;
 dhcp_stopped=true;
 return dhcp_reports_already_stopped?ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED:ESP_OK;}
void esp_netif_destroy(esp_netif_t *p)
{assert(p==&netif && netif_live && !attached && !defaults_live && !driver_live);
 for(unsigned i=0;i<3U;++i)assert(!registrations[i].active);
 assert(dhcp_stopped);netif_live=false;++destroy_calls;}
esp_err_t esp_wifi_start(void){++start_calls;return fail_start?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_stop(void)
{
 ++stop_calls;
 if(inject_late_events_during_stop) {
     for(unsigned i=0;i<3U;++i)
         if(registrations[i].active && registrations[i].base==WIFI_EVENT)
             registrations[i].handler(registrations[i].argument,WIFI_EVENT,
                                       WIFI_EVENT_STA_STOP,NULL);
     for(unsigned i=0;i<3U;++i)
         if(registrations[i].active && registrations[i].base==IP_EVENT &&
            registrations[i].id==IP_EVENT_STA_GOT_IP) {
             ip_event_got_ip_t got={.esp_netif=&netif,.ip_changed=false};
             registrations[i].handler(registrations[i].argument,IP_EVENT,
                                       IP_EVENT_STA_GOT_IP,&got);
         }
 }
 if(fail_stop)return ESP_FAIL;
 return stop_reports_not_started?ESP_ERR_WIFI_NOT_STARTED:ESP_OK;
}
esp_err_t esp_wifi_connect(void){++connect_calls;return fail_connect?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_disconnect(void){++disconnect_calls;return fail_disconnect?ESP_FAIL:ESP_OK;}

esp_err_t esp_event_handler_instance_register(esp_event_base_t b,int32_t id,
                    esp_event_handler_t fn,void *arg,esp_event_handler_instance_t *out)
{
 ++registration_calls;
 if (fail_registration_at != 0U && registration_calls == fail_registration_at)
     return ESP_FAIL;
 for(unsigned i=0;i<3U;++i)
  if(!registrations[i].active){
   registrations[i]=(record_t){b,id,fn,arg,true};
   *out=&registrations[i];return ESP_OK;
  }
 return ESP_FAIL;
}
esp_err_t esp_event_handler_instance_unregister(esp_event_base_t b,int32_t id,
                                                 esp_event_handler_instance_t x)
{
 record_t *r=x;
 assert(r && r->active && r->base==b && r->id==id);
 ++unregistration_calls;
 /* Deterministic in-flight delivery while owner is stopping: queue and
  * netif must remain valid until unregister synchronizes with the loop. */
 r->handler(r->argument,r->base,r->id,NULL);
 if(unregistration_calls==fail_unregistration_at)return ESP_FAIL;
 r->active=false;
 return ESP_OK;
}
static void emit(esp_event_base_t base,int32_t id,void *data)
{
 for(unsigned i=0;i<3U;++i) {
  record_t *r=&registrations[i];
  if(r->active && r->base==base && (r->id==id || r->id==ESP_EVENT_ANY_ID))
   r->handler(r->argument,base,id,data);
 }
}
static void notice(wifi_link_action_t action,void *context)
{
 assert(context==&netif && action>0 && action<=WIFI_LINK_RESET_LINK);
 ++notifications[action];
}
static void start_valid(bool require_pmf)
{
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
        require_pmf,notice,&netif)==ESP_OK);
 assert(storage_calls==1U && config_calls==1U);
 assert(last_cfg.sta.pmf_cfg.required==require_pmf);
 assert(!memcmp(last_cfg.sta.ssid,"lab-network",11U));
 assert(!memcmp(last_cfg.sta.password,"fixture-only-password",21U));
 assert(!wifi_sta_service_has_ip());
}
static void invalid_credentials(void)
{
 reset_mock();
 assert(wifi_sta_service_start_ram_only("","fixture-only-password",
                         false,NULL,NULL)==ESP_ERR_INVALID_ARG);
 assert(wifi_sta_service_start_ram_only("lab-network","short",
                         false,NULL,NULL)==ESP_ERR_INVALID_ARG);
 assert(wifi_sta_service_start_ram_only(NULL,"fixture-only-password",
                         false,NULL,NULL)==ESP_ERR_INVALID_ARG);
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
                         false,NULL,NULL)==ESP_ERR_INVALID_ARG);
 assert(init_calls==0 && queues_created==queues_deleted);
 puts("STA_SERVICE_INVALID_CREDENTIALS_NO_SIDE_EFFECTS_PASS");
}
/* Each published lifecycle is isolated in a process: production latches
 * must never be reset by the mock. Pre-publication OOM remains retryable. */
static void init_failure_cleanup(unsigned stage)
{
 reset_mock();
 fail_queue=stage==0;fail_new=stage==1;fail_attach=stage==2;
 fail_defaults=stage==3;fail_mode=stage==4;fail_storage=stage==5;
 fail_config=stage==6;fail_start=stage==7;
 if(stage>=8)fail_registration_at=stage-7;
 esp_err_t expected=stage<2?ESP_ERR_NO_MEM:ESP_FAIL;
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==expected);
 assert(!netif_live && !attached && !defaults_live && !driver_live);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 for(unsigned i=0;i<3U;++i)assert(!registrations[i].active);
 if(stage>=2) {
  assert(clear_calls==1 && destroy_calls==1 && start_calls==stop_calls);
  assert(wifi_sta_service_faulted());
  unsigned before=registration_calls+init_calls+queues_created;
  assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_ERR_INVALID_STATE);
  assert(before==registration_calls+init_calls+queues_created);
 } else {
  reset_mock();start_valid(false);
  assert(wifi_sta_service_stop()==ESP_OK);
 }
 puts("STA_SERVICE_FAILED_INIT_CLEANUP_PASS");
}
static void connectivity_and_ip_loss(void)
{
 reset_mock();start_valid(true);
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
               false,NULL,NULL)==ESP_ERR_INVALID_STATE);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 ip_event_got_ip_t data={.esp_netif=&netif,.ip_changed=false};
 esp_netif_t other={0};
 data.esp_netif=&other;
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&data);
 assert(wifi_sta_service_pump()==ESP_OK);
 assert(!wifi_sta_service_has_ip());
 data.esp_netif=&netif;
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&data);
 assert(wifi_sta_service_pump()==ESP_OK);
 assert(wifi_sta_service_has_ip() && notifications[WIFI_LINK_IP_READY]==1);
 data.ip_changed=true;
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&data);
 assert(wifi_sta_service_pump()==ESP_OK);
 assert(notifications[WIFI_LINK_IP_CHANGED]==1);
 emit(IP_EVENT,IP_EVENT_STA_LOST_IP,NULL);
 assert(wifi_sta_service_pump()==ESP_OK);
 assert(!wifi_sta_service_has_ip() && disconnect_calls==1);
 assert(notifications[WIFI_LINK_RESET_LINK]==1);
 emit(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
 assert(wifi_sta_service_pump()==ESP_OK);
 set_time_ms(999);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 set_time_ms(1000);
 assert(wifi_sta_service_pump()==ESP_FAIL && connect_calls==1);
 assert(wifi_sta_service_faulted());
 assert(wifi_sta_service_stop()==ESP_OK);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 assert(start_calls==stop_calls && wifi_sta_service_faulted());
 puts("STA_SERVICE_CONNECT_IP_CHANGE_LOSS_RETRY_BLOCKED_PASS");
}
static void connect_error_dhcp_timeout(bool connect_error)
{
 reset_mock();start_valid(false);
 fail_connect=connect_error;
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 fail_connect=false;
 if(!connect_error) {
  set_time_ms(29999);
  assert(wifi_sta_service_pump()==ESP_OK && disconnect_calls==0);
  set_time_ms(30000);
  assert(wifi_sta_service_pump()==ESP_OK && disconnect_calls==1);
 }
 uint64_t due=connect_error?1000U:31000U;
 set_time_ms(due-1U);
 ip_event_got_ip_t stale={.esp_netif=&netif};
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&stale);
 assert(wifi_sta_service_pump()==ESP_OK && !wifi_sta_service_has_ip());
 set_time_ms(due);
 assert(wifi_sta_service_pump()==ESP_FAIL && connect_calls==1);
 assert(wifi_sta_service_faulted() && !wifi_sta_service_has_ip());
 assert(notifications[WIFI_LINK_IP_READY]==0);
 assert(wifi_sta_service_stop()==ESP_OK);
 puts("STA_SERVICE_CONNECT_ERROR_OR_DHCP_TIMEOUT_RETRY_BLOCKED_PASS");
}
static void queue_overflow_fail_stop(void)
{
 reset_mock();start_valid(false);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK);
 ip_event_got_ip_t got={.esp_netif=&netif,.ip_changed=false};
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
 assert(wifi_sta_service_pump()==ESP_OK && wifi_sta_service_has_ip());
 for(unsigned i=0;i<20U;++i)emit(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
 assert(!wifi_sta_service_has_ip());
 assert(wifi_sta_service_pump()==ESP_FAIL);
 assert(wifi_sta_service_faulted() && notifications[WIFI_LINK_CLOSE_SOCKETS]==1);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
                    false,NULL,NULL)==ESP_ERR_INVALID_STATE);
 puts("STA_SERVICE_EVENT_QUEUE_OVERFLOW_FAIL_CLOSED_PASS");
}
static void late_events_and_repeated_stop(void)
{
 reset_mock();start_valid(false);
 record_t old[3];memcpy(old,registrations,sizeof(old));
 assert(wifi_sta_service_stop()==ESP_OK);
 for(unsigned i=0;i<3;++i)
  old[i].handler(old[i].argument,old[i].base,old[i].id,NULL);
 assert(wifi_sta_service_stop()==ESP_OK && stop_calls==1 && destroy_calls==1);
 assert(wifi_sta_service_pump()==ESP_ERR_INVALID_STATE);
 assert(!wifi_sta_service_has_ip() && queues_created==queues_deleted);
 puts("STA_LATE_EVENTS_IDEMPOTENT_STOP_PASS");
}
static void cleanup_fault(unsigned stage)
{
 reset_mock();start_valid(false);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK);
 ip_event_got_ip_t got={.esp_netif=&netif};
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
 assert(wifi_sta_service_pump()==ESP_OK && wifi_sta_service_has_ip());
 fail_stop=stage==0;fail_clear=stage==4;fail_dhcp=stage==5;fail_deinit=stage==6;
 if(stage>=1 && stage<=3)fail_unregistration_at=stage;
 assert(wifi_sta_service_stop()==ESP_FAIL);
 assert(wifi_sta_service_faulted() && !wifi_sta_service_has_ip());
 assert(wifi_sta_service_cleanup_error()==ESP_FAIL);
 assert(notifications[WIFI_LINK_CLOSE_SOCKETS]==1 && destroy_calls==0);
 unsigned calls=stop_calls+unregistration_calls+clear_calls+dhcp_calls+deinit_calls;
 for(unsigned i=0;i<10;++i) {
  emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
  emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
  assert(wifi_sta_service_stop()==ESP_FAIL);
  assert(wifi_sta_service_pump()==ESP_ERR_INVALID_STATE);
 }
 assert(calls==stop_calls+unregistration_calls+clear_calls+dhcp_calls+deinit_calls);
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_ERR_INVALID_STATE);
 assert(queues_created==queues_deleted+1 && netif_live);
 puts("STA_CLEANUP_FAILURE_QUARANTINE_NO_RETRY_PASS");
}
/* T-201-C: predeclared safety invariants for life-cycle failures. */
static void lifecycle_start_failure_stop_not_started(void)
{
 reset_mock();
 fail_start=true;stop_reports_not_started=true;
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
                                       false,notice,&netif)==ESP_FAIL);
 assert(start_calls==1 && stop_calls==1);
 assert(wifi_sta_service_faulted());
 assert(wifi_sta_service_cleanup_error()==ESP_ERR_WIFI_NOT_STARTED);
 assert(queues_created==queues_deleted+1 && netif_live && attached);
 assert(driver_live && destroy_calls==0);
 assert(wifi_sta_service_pump()==ESP_ERR_INVALID_STATE);
 unsigned count=stop_calls+clear_calls+destroy_calls+deinit_calls;
 assert(wifi_sta_service_stop()==ESP_ERR_WIFI_NOT_STARTED);
 assert(stop_calls+clear_calls+destroy_calls+deinit_calls==count);
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
                                       false,notice,&netif)==ESP_ERR_INVALID_STATE);
 puts("T201C_EARLY_START_FAILURE_STOP_NOT_STARTED_QUARANTINED");
}
static void lifecycle_start_failure_stop_succeeds(void)
{
 reset_mock();
 fail_start=true;
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
                                       false,notice,&netif)==ESP_FAIL);
 assert(start_calls==1 && stop_calls==1);
 assert(wifi_sta_service_cleanup_error()==ESP_OK);
 assert(!netif_live && !driver_live && !attached && !defaults_live);
 assert(queues_created==queues_deleted);
 /* A mock cannot prove SDK-internal post-failure rollback correctness. */
 puts("T201C_START_FAILURE_STOP_SUCCESS_CLEANUP_CONTRACT_PASS");
}
static void lifecycle_dhcp_already_stopped(void)
{
 reset_mock();start_valid(true);
 dhcp_reports_already_stopped=true;
 assert(wifi_sta_service_stop()==ESP_OK);
 assert(dhcp_calls==1 && destroy_calls==1);
 assert(wifi_sta_service_faulted());
 assert(wifi_sta_service_cleanup_error()==ESP_OK);
 assert(queues_created==queues_deleted);
 puts("T201C_DHCP_ALREADY_STOPPED_ACCEPTED");
}
static void lifecycle_dhcp_if_not_ready(void)
{
 reset_mock();start_valid(true);
 dhcp_reports_if_not_ready=true;
 assert(wifi_sta_service_stop()==ESP_ERR_ESP_NETIF_IF_NOT_READY);
 assert(wifi_sta_service_faulted());
 assert(wifi_sta_service_cleanup_error()==ESP_ERR_ESP_NETIF_IF_NOT_READY);
 assert(dhcp_calls==1 && destroy_calls==0 && netif_live);
 assert(driver_live && queues_created==queues_deleted+1);
 assert(wifi_sta_service_stop()==ESP_ERR_ESP_NETIF_IF_NOT_READY);
 assert(dhcp_calls==1); /* quarantine is sticky */
 puts("T201C_DHCP_IF_NOT_READY_QUARANTINE");
}
static void lifecycle_events_during_stop(void)
{
 reset_mock();start_valid(true);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK);
 ip_event_got_ip_t got={.esp_netif=&netif};
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
 assert(wifi_sta_service_pump()==ESP_OK && wifi_sta_service_has_ip());
 inject_late_events_during_stop=true;
 assert(wifi_sta_service_stop()==ESP_OK);
 assert(notifications[WIFI_LINK_CLOSE_SOCKETS]==1);
 assert(notifications[WIFI_LINK_IP_READY]==1);
 assert(!wifi_sta_service_has_ip() && wifi_sta_service_faulted());
 assert(queues_created==queues_deleted && destroy_calls==1);
 assert(wifi_sta_service_pump()==ESP_ERR_INVALID_STATE);
 puts("T201C_EVENTS_DURING_STOP_IGNORED");
}
/* The option-C contract forbids creating the new session at all. Test
 * both old pointer identities and retained callback invocations after free. */
static void lifecycle_late_ip_restart_blocked(bool same_address)
{
 reset_mock();start_valid(false);
 record_t old[3];memcpy(old,registrations,sizeof(old));
 assert(wifi_sta_service_stop()==ESP_OK);
 assert(wifi_sta_service_faulted());
 esp_netif_t other={0};
 ip_event_got_ip_t stale={.esp_netif=same_address?&netif:&other};
 unsigned calls=registration_calls+init_calls+start_calls+queues_created;
 for(unsigned n=0;n<1000U;++n) {
  assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
                                       false,notice,&netif)==ESP_ERR_INVALID_STATE);
  emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&stale);
  emit(IP_EVENT,IP_EVENT_STA_LOST_IP,&stale);
  /* Adversarial retained callback, stronger than successful unregister's
   * real contract; it must exit before touching freed callback targets. */
  for(unsigned i=0;i<3U;++i)
   old[i].handler(old[i].argument,old[i].base,old[i].id,&stale);
  assert(wifi_sta_service_pump()==ESP_ERR_INVALID_STATE);
  assert(!wifi_sta_service_has_ip());
  assert(wifi_sta_service_stop()==ESP_OK);
 }
 assert(notifications[WIFI_LINK_IP_READY]==0);
 assert(calls==registration_calls+init_calls+start_calls+queues_created);
 assert(unregistration_calls==3 && destroy_calls==1 && stop_calls==1);
 assert(queues_created==queues_deleted);
 puts(same_address?"T201D_SAME_ADDRESS_RESTART_BLOCKED_PASS":
                   "T201D_DIFFERENT_ADDRESS_RESTART_BLOCKED_PASS");
}

static void disconnect_during_dhcp_and_stale_retry(void)
{
 reset_mock();start_valid(false);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 ip_event_got_ip_t stale={.esp_netif=&netif};
 emit(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
 emit(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&stale);
 assert(wifi_sta_service_pump()==ESP_OK && !wifi_sta_service_has_ip());
 set_time_ms(999);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 set_time_ms(1000);
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&stale);
 assert(wifi_sta_service_pump()==ESP_FAIL);
 /* There is no second source attempt to which stale data can be attributed. */
 assert(connect_calls==1 && wifi_sta_service_faulted());
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&stale);
 assert(!wifi_sta_service_has_ip() && notifications[WIFI_LINK_IP_READY]==0);
 assert(wifi_sta_service_stop()==ESP_OK && destroy_calls==1);
 puts("T201D_DHCP_DISCONNECT_STALE_RETRY_BLOCKED_PASS");
}

static void duplicate_events(void)
{
 reset_mock();start_valid(false);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 ip_event_got_ip_t got={.esp_netif=&netif};
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
 assert(wifi_sta_service_pump()==ESP_OK && wifi_sta_service_has_ip());
 assert(notifications[WIFI_LINK_IP_READY]==1);
 emit(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
 emit(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&got);
 assert(wifi_sta_service_pump()==ESP_OK && !wifi_sta_service_has_ip());
 assert(notifications[WIFI_LINK_CLOSE_SOCKETS]==1);
 assert(notifications[WIFI_LINK_IP_READY]==1);
 assert(wifi_sta_service_stop()==ESP_OK);
 assert(notifications[WIFI_LINK_CLOSE_SOCKETS]==1);
 puts("T201D_DUPLICATES_NO_FALSE_ONLINE_PASS");
}

/* Independent oracle: failed timeout disconnect cannot permit retry or IP. */
static void disconnect_failure(void)
{
 reset_mock();start_valid(false);
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK);
 fail_disconnect=true;
 set_time_ms(30000);
 assert(wifi_sta_service_pump()==ESP_FAIL);
 assert(wifi_sta_service_faulted() && !wifi_sta_service_has_ip());
 assert(disconnect_calls==1 && connect_calls==1 && stop_calls==1);
 ip_event_got_ip_t stale={.esp_netif=&netif};
 emit(IP_EVENT,IP_EVENT_STA_GOT_IP,&stale);
 assert(notifications[WIFI_LINK_IP_READY]==0);
 assert(wifi_sta_service_stop()==ESP_OK && destroy_calls==1);
 assert(queues_created==queues_deleted);
 puts("T201E_DISCONNECT_FAILURE_FAIL_CLOSED_PASS");
}

int main(int argc, char **argv)
{
 if(argc==2) {
  if(!strcmp(argv[1],"t201e-disconnect-error")) disconnect_failure();
  else if(!strcmp(argv[1],"t201c-early")) lifecycle_start_failure_stop_not_started();
  else if(!strcmp(argv[1],"t201c-start")) lifecycle_start_failure_stop_succeeds();
  else if(!strcmp(argv[1],"t201c-dhcp-stopped")) lifecycle_dhcp_already_stopped();
  else if(!strcmp(argv[1],"t201c-dhcp-unready")) lifecycle_dhcp_if_not_ready();
  else if(!strcmp(argv[1],"t201c-stop-events")) lifecycle_events_during_stop();
  else if(!strcmp(argv[1],"t201c-old-netif")) lifecycle_late_ip_restart_blocked(false);
  else if(!strcmp(argv[1],"t201c-aba")) lifecycle_late_ip_restart_blocked(true);
  else if(!strcmp(argv[1],"invalid")) invalid_credentials();
  else if(!strncmp(argv[1],"setup-",6)) init_failure_cleanup((unsigned)strtoul(argv[1]+6,NULL,10));
  else if(!strcmp(argv[1],"connectivity")) connectivity_and_ip_loss();
  else if(!strcmp(argv[1],"connect-error")) connect_error_dhcp_timeout(true);
  else if(!strcmp(argv[1],"dhcp-timeout")) connect_error_dhcp_timeout(false);
  else if(!strcmp(argv[1],"late")) late_events_and_repeated_stop();
  else if(!strcmp(argv[1],"overflow")) queue_overflow_fail_stop();
  else if(!strcmp(argv[1],"t201d-dhcp-disconnect")) disconnect_during_dhcp_and_stale_retry();
  else if(!strcmp(argv[1],"t201d-duplicates")) duplicate_events();
  else if(!strcmp(argv[1],"init")) {
   reset_mock();fail_init=true;
   assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_FAIL);
   assert(wifi_sta_service_faulted() && queues_created==queues_deleted);
   assert(!netif_live && deinit_calls==0 && clear_calls==1);
   assert(wifi_sta_service_stop()==ESP_OK);
   assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_ERR_INVALID_STATE);
   puts("STA_INIT_FAILURE_NO_RETRY_PASS");
  } else cleanup_fault((unsigned)strtoul(argv[1],NULL,10));
  return 0;
 }
 fputs("Specify one isolated scenario per process\n",stderr);
 return 2;
}
