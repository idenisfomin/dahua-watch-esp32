#ifndef SDK_H
#define SDK_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM -2
#define ESP_ERR_TIMEOUT -3
#define ESP_EVENT_ANY_ID -1
#define ESP_LOG_NONE 0
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
#define WIFI_STORAGE_RAM 1
#define WIFI_MODE_STA 1
#define WIFI_IF_STA 0
#define WIFI_AUTH_WPA2_PSK 3
#define WIFI_INIT_CONFIG_DEFAULT() ((wifi_init_config_t){1})
#define ESP_NETIF_DEFAULT_WIFI_STA() ((esp_netif_config_t){1})
typedef const char *esp_event_base_t;
#define ESP_EVENT_DEFINE_BASE(x) const char *x=#x
extern const char *WIFI_EVENT,*IP_EVENT;
enum {WIFI_EVENT_STA_START=1,WIFI_EVENT_STA_CONNECTED,WIFI_EVENT_STA_DISCONNECTED,WIFI_EVENT_STA_STOP};
enum {IP_EVENT_STA_GOT_IP=10,IP_EVENT_STA_LOST_IP};
typedef void *TaskHandle_t;
typedef struct {unsigned cap,size,n,head,tail;uint8_t *buf;} StaticQueue_t;
typedef StaticQueue_t *QueueHandle_t;
typedef struct {int nvs_enable;} wifi_init_config_t;
typedef struct {struct {char ssid[32],password[64];struct{int authmode;}threshold;struct{bool capable,required;}pmf_cfg;}sta;}wifi_config_t;
typedef struct {int x;} esp_netif_t;
typedef struct {int dhcp;} esp_netif_config_t;
typedef struct {struct{uint32_t addr;}ip;}esp_netif_ip_info_t;
typedef void (*esp_event_handler_t)(void *,esp_event_base_t,int32_t,void *);
typedef void *esp_event_handler_instance_t;
QueueHandle_t xQueueCreateStatic(unsigned,unsigned,uint8_t*,StaticQueue_t*);
int xQueueSend(QueueHandle_t,const void*,unsigned);
int xQueueReceive(QueueHandle_t,void*,unsigned);
int xTaskCreate(void (*)(void*),const char*,unsigned,void*,unsigned,void*);
void vTaskDelay(unsigned);
int xPortGetCoreID(void);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
int64_t esp_timer_get_time(void);
void esp_log_level_set(const char*,int);
esp_err_t esp_netif_init(void);
esp_err_t esp_event_loop_create_default(void);
esp_err_t esp_event_handler_instance_register(esp_event_base_t,int32_t,esp_event_handler_t,void*,esp_event_handler_instance_t*);
esp_err_t esp_event_post(esp_event_base_t,int32_t,const void*,size_t,unsigned);
esp_netif_t *esp_netif_new(const esp_netif_config_t*);
esp_err_t esp_netif_attach_wifi_station(esp_netif_t*);
esp_err_t esp_wifi_set_default_wifi_sta_handlers(void);
esp_err_t esp_wifi_init(const wifi_init_config_t*);
esp_err_t esp_wifi_set_storage(int);
esp_err_t esp_wifi_set_mode(int);
esp_err_t esp_wifi_set_config(int,wifi_config_t*);
esp_err_t esp_wifi_start(void);
esp_err_t esp_wifi_stop(void);
esp_err_t esp_wifi_connect(void);
esp_err_t esp_wifi_disconnect(void);
esp_err_t esp_netif_dhcpc_stop(esp_netif_t*);
esp_err_t esp_netif_get_ip_info(esp_netif_t*,esp_netif_ip_info_t*);
bool esp_netif_is_netif_up(esp_netif_t*);
#endif
