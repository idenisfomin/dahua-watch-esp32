#include "sdk.h"
#include <assert.h>
#include <string.h>
#include <pthread.h>
static pthread_mutex_t qlock=PTHREAD_MUTEX_INITIALIZER;
const char *WIFI_EVENT="wifi",*IP_EVENT="ip";
unsigned calls,fail_at,connect_calls,stop_calls;int64_t mock_time;
static esp_netif_t iface;
static bool ram;
static wifi_config_t *transient_cfg;
static int call(void){return ++calls==fail_at?ESP_FAIL:ESP_OK;}
QueueHandle_t xQueueCreateStatic(unsigned n,unsigned sz,uint8_t *buf,StaticQueue_t *q){if(call())return NULL;*q=(StaticQueue_t){.cap=n,.size=sz,.buf=buf};return q;}
int xQueueSend(QueueHandle_t q,const void *p,unsigned timeout){assert(q&&timeout==0);pthread_mutex_lock(&qlock);if(q->n==q->cap){pthread_mutex_unlock(&qlock);return 0;}memcpy(q->buf+q->tail*q->size,p,q->size);q->tail=(q->tail+1)%q->cap;++q->n;pthread_mutex_unlock(&qlock);return pdPASS;}
int xQueueReceive(QueueHandle_t q,void *p,unsigned timeout){assert(q&&timeout==0);pthread_mutex_lock(&qlock);if(!q->n){pthread_mutex_unlock(&qlock);return 0;}memcpy(p,q->buf+q->head*q->size,q->size);q->head=(q->head+1)%q->cap;--q->n;pthread_mutex_unlock(&qlock);return pdPASS;}
int xTaskCreate(void (*fn)(void*),const char *name,unsigned stack,void *arg,unsigned priority,void *out){(void)fn;(void)name;(void)arg;(void)priority;(void)out;assert(stack==4096);return call()?0:pdPASS;}
void vTaskDelay(unsigned n){(void)n;}
int xPortGetCoreID(void){return 0;}
TaskHandle_t xTaskGetCurrentTaskHandle(void){return NULL;}
int64_t esp_timer_get_time(void){return mock_time;}
void esp_log_level_set(const char *s,int level){(void)s;(void)level;}
esp_err_t esp_netif_init(void){return call();}
esp_err_t esp_event_loop_create_default(void){return call();}
esp_err_t esp_event_handler_instance_register(esp_event_base_t b,int32_t id,esp_event_handler_t cb,void *arg,esp_event_handler_instance_t *out){(void)b;(void)id;(void)cb;(void)arg;int rc=call();if(!rc)*out=&iface;return rc;}
esp_err_t esp_event_post(esp_event_base_t b,int32_t id,const void *p,size_t n,unsigned t){(void)b;(void)id;(void)p;(void)n;assert(t==0);return call();}
esp_netif_t *esp_netif_new(const esp_netif_config_t *c){assert(c->dhcp);return call()?NULL:&iface;}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *p){assert(p==&iface);return call();}
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void){return call();}
esp_err_t esp_wifi_init(const wifi_init_config_t *c){assert(c->nvs_enable==0);return call();}
esp_err_t esp_wifi_set_storage(int s){assert(s==WIFI_STORAGE_RAM);int rc=call();if(!rc)ram=true;return rc;}
esp_err_t esp_wifi_set_mode(int m){assert(m==WIFI_MODE_STA);return call();}
esp_err_t esp_wifi_set_config(int iface_id,wifi_config_t *c){assert(iface_id==WIFI_IF_STA&&ram&&c->sta.threshold.authmode==WIFI_AUTH_WPA2_PSK&&c->sta.pmf_cfg.capable);transient_cfg=c;return call();}
esp_err_t esp_wifi_start(void){assert(transient_cfg);for(unsigned i=0;i<sizeof(*transient_cfg);++i)assert(((unsigned char*)transient_cfg)[i]==0);transient_cfg=NULL;return call();}
esp_err_t esp_wifi_stop(void){++stop_calls;return call();}
esp_err_t esp_wifi_connect(void){++connect_calls;return call();}
esp_err_t esp_wifi_disconnect(void){return call();}
esp_err_t esp_netif_dhcpc_stop(esp_netif_t *p){assert(p==&iface);return call();}
esp_err_t esp_netif_get_ip_info(esp_netif_t *p,esp_netif_ip_info_t *ip){assert(p==&iface);ip->ip.addr=42;return call();}
bool esp_netif_is_netif_up(esp_netif_t *p){assert(p==&iface);return true;}
