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
static bool fail_storage,fail_config,fail_connect,fail_start;
static unsigned registration_calls, fail_registration_at;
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
 clock_us=0;
 memset(&last_cfg,0,sizeof(last_cfg));
}
int64_t esp_timer_get_time(void){return clock_us;}
static void set_time_ms(uint64_t ms){clock_us=(int64_t)(ms*1000U);}

QueueHandle_t xQueueCreate(unsigned count,size_t size)
{
 assert(count==16U && size<=16U);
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
void vQueueDelete(QueueHandle_t q){assert(q);free(q);++queues_deleted;}

esp_err_t esp_wifi_init(const wifi_init_config_t *c){assert(c);++init_calls;return ESP_OK;}
esp_err_t esp_wifi_deinit(void){++deinit_calls;return ESP_OK;}
esp_err_t esp_wifi_set_storage(int x)
{
 assert(x==WIFI_STORAGE_RAM);
 ++storage_calls;storage_order=++order;
 return fail_storage?ESP_FAIL:ESP_OK;
}
esp_err_t esp_wifi_set_mode(int x){assert(x==WIFI_MODE_STA);return ESP_OK;}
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
esp_netif_t *esp_netif_create_default_wifi_sta(void){return &netif;}
void esp_netif_destroy_default_wifi(void *p){assert(p==&netif);}
esp_err_t esp_wifi_start(void){++start_calls;return fail_start?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_stop(void){++stop_calls;return ESP_OK;}
esp_err_t esp_wifi_connect(void){++connect_calls;return fail_connect?ESP_FAIL:ESP_OK;}
esp_err_t esp_wifi_disconnect(void){++disconnect_calls;return ESP_OK;}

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
static void init_failure_cleanup(void)
{
 reset_mock();fail_storage=true;
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_FAIL);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 reset_mock();fail_config=true;
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_FAIL);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 reset_mock();fail_start=true;
 assert(wifi_sta_service_start_ram_only("lab-network","fixture-only-password",
              false,notice,&netif)==ESP_FAIL);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 assert(start_calls==stop_calls);
 for (unsigned n=1U;n<=3U;++n) {
     reset_mock();
     fail_registration_at=n;
     assert(wifi_sta_service_start_ram_only("lab-network",
              "fixture-only-password",false,notice,&netif)==ESP_FAIL);
     assert(init_calls==deinit_calls && queues_created==queues_deleted);
     for (unsigned i=0;i<3U;++i) assert(!registrations[i].active);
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
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==2);
 assert(wifi_sta_service_stop()==ESP_OK);
 assert(init_calls==deinit_calls && queues_created==queues_deleted);
 assert(start_calls==stop_calls && !wifi_sta_service_faulted());
 puts("STA_SERVICE_CONNECT_IP_CHANGE_LOSS_RECOVERY_PASS");
}
static void connect_error_dhcp_timeout(void)
{
 reset_mock();start_valid(false);
 fail_connect=true;
 emit(WIFI_EVENT,WIFI_EVENT_STA_START,NULL);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==1);
 fail_connect=false;
 set_time_ms(1000);
 assert(wifi_sta_service_pump()==ESP_OK && connect_calls==2);
 set_time_ms(31000);
 assert(wifi_sta_service_pump()==ESP_OK && disconnect_calls==1);
 assert(wifi_sta_service_stop()==ESP_OK);
 puts("STA_SERVICE_CONNECT_ERROR_DHCP_TIMEOUT_PASS");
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
int main(void)
{
 invalid_credentials();
 init_failure_cleanup();
 connectivity_and_ip_loss();
 connect_error_dhcp_timeout();
 queue_overflow_fail_stop(); /* sticky fatal last */
 puts("STA_SERVICE_HOST_TESTS_PASS");
}
