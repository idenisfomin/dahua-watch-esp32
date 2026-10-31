#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include <inttypes.h>
#include "observer.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
ESP_EVENT_DEFINE_BASE(DIAG_MARKER);
typedef struct { obs_event event; int32_t id; int base,core; int64_t at; TaskHandle_t task; } record;
typedef struct { char line[112]; } command;
static StaticQueue_t eq_storage,cq_storage;
static uint8_t eq_bytes[32*sizeof(record)],cq_bytes[4*sizeof(command)];
static QueueHandle_t eq,cq;
static atomic_uint dropped;
static esp_netif_t *netif;
static observer state;
static bool armed,initialized,started;
static esp_event_handler_instance_t wh,ih,mh;
static int64_t connect_at,marker_at;
static void wipe(void *p,size_t n){volatile unsigned char *s=p;while(n--)*s++=0;}
static bool checked(const char *name,esp_err_t rc){
 printf("call=%s rc=%d observed_us=%" PRId64 " attempt=%" PRIu32 "\n",name,rc,esp_timer_get_time(),state.attempt);
 if(rc!=ESP_OK)observe(&state,O_ERROR);
 return rc==ESP_OK;
}
static void callback(void *arg,esp_event_base_t base,int32_t id,void *data){
 (void)arg;(void)data;
 record r={.id=id,.core=xPortGetCoreID(),.at=esp_timer_get_time(),.task=xTaskGetCurrentTaskHandle()};
 if(base==WIFI_EVENT){r.base=1;switch(id){
 case WIFI_EVENT_STA_START:r.event=O_START;break;
 case WIFI_EVENT_STA_CONNECTED:r.event=O_CONNECTED;break;
 case WIFI_EVENT_STA_DISCONNECTED:r.event=O_DISCONNECTED;break;
 case WIFI_EVENT_STA_STOP:r.event=O_STOP;break;default:return;}}
 else if(base==IP_EVENT){r.base=2;if(id==IP_EVENT_STA_GOT_IP)r.event=O_IP;else if(id==IP_EVENT_STA_LOST_IP)r.event=O_LOST;else return;}
 else {r.base=3;r.event=O_ACK;}
 if(xQueueSend(eq,&r,0)!=pdPASS){unsigned v=atomic_load(&dropped);if(v!=UINT32_MAX)atomic_store(&dropped,v+1);}
}
static void input(void *unused){
 (void)unused;command c;
 for(;;){memset(&c,0,sizeof(c));
 if(fgets(c.line,sizeof(c.line),stdin)){
  if(!strchr(c.line,'\n')){int ch;while((ch=getchar())!='\n'&&ch!=EOF){} wipe(&c,sizeof(c));continue;}
  if(xQueueSend(cq,&c,0)!=pdPASS)puts("command rejected: queue full");
 }
 wipe(&c,sizeof(c));vTaskDelay(pdMS_TO_TICKS(20));}
}
static void execute(command *c){
 if(!strcmp(c->line,"ARM TEST\n")){armed=true;puts("armed test-only; radio remains off");return;}
 if(!armed||state.fault)return;
 if(!strncmp(c->line,"JOIN ",5)&&!initialized){
  char ssid[33]={0},pass[64]={0},extra;
  int fields=sscanf(c->line+5,"%32s %63s %c",ssid,pass,&extra);
  if(fields!=2||strlen(pass)<8){wipe(pass,sizeof(pass));wipe(ssid,sizeof(ssid));return;}
  /* Single initialization; no retry after any partial failure. */
  initialized=true;
  netif=esp_netif_create_default_wifi_sta();
  wifi_init_config_t ic=WIFI_INIT_CONFIG_DEFAULT();ic.nvs_enable=0;
  bool ok=checked("wifi_init",esp_wifi_init(&ic));
  if(ok)ok=checked("storage_RAM",esp_wifi_set_storage(WIFI_STORAGE_RAM));
  if(ok)ok=checked("mode_STA",esp_wifi_set_mode(WIFI_MODE_STA));
  wifi_config_t cfg={0};memcpy(cfg.sta.ssid,ssid,strlen(ssid));memcpy(cfg.sta.password,pass,strlen(pass));
  cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;cfg.sta.pmf_cfg.capable=true;
  wipe(ssid,sizeof(ssid));wipe(pass,sizeof(pass));
  if(ok)ok=checked("config",esp_wifi_set_config(WIFI_IF_STA,&cfg));
  wipe(&cfg,sizeof(cfg));
  if(ok){started=checked("start",esp_wifi_start());}
 }else if(!strcmp(c->line,"CONNECT\n")&&started){
  if(state.attempt==UINT32_MAX){observe(&state,O_ERROR);return;}
  ++state.attempt;state.ip=state.validated=false;connect_at=esp_timer_get_time();
  checked("connect",esp_wifi_connect());
 }else if(!strcmp(c->line,"DISCONNECT\n")&&started){
  connect_at=0;state.ip=state.validated=false;checked("disconnect",esp_wifi_disconnect());
 }else if(!strcmp(c->line,"MARK\n")&&!marker_at){
  marker_at=esp_timer_get_time();
  checked("marker_post_NOT_quiescence",esp_event_post(DIAG_MARKER,0,NULL,0,0));
 }else if(!strcmp(c->line,"DHCP_STOP\n")&&netif){
  state.ip=state.validated=false;checked("dhcp_stop",esp_netif_dhcpc_stop(netif));
 }else if(!strcmp(c->line,"STOP\n")&&started){
  connect_at=0;state.ip=state.validated=false;
  if(checked("stop",esp_wifi_stop()))started=false;
  /* No destroy/unregister: targets live until reboot, avoid partial free. */
 }
}
void app_main(void){
 esp_log_level_set("*",ESP_LOG_NONE); /* suppress SDK network identity logs */
 eq=xQueueCreateStatic(32,sizeof(record),eq_bytes,&eq_storage);
 cq=xQueueCreateStatic(4,sizeof(command),cq_bytes,&cq_storage);
 if(!eq||!cq)return;
 if(!checked("netif_init",esp_netif_init())||!checked("event_loop",esp_event_loop_create_default()))return;
 if(!checked("register_wifi",esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,callback,NULL,&wh)))return;
 if(!checked("register_ip",esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,callback,NULL,&ih)))return;
 if(!checked("register_marker",esp_event_handler_instance_register(DIAG_MARKER,0,callback,NULL,&mh)))return;
 puts("MODE A passive; TRANSPORT_DISABLED; source_time=UNKNOWN producer=UNKNOWN. Test-only UART commands; no echo.");
 if(xTaskCreate(input,"diag_input",4096,NULL,3,NULL)!=pdPASS){observe(&state,O_ERROR);return;}
 for(;;){
  unsigned lost=atomic_load(&dropped);if(lost){observe(&state,O_ERROR);printf("lost=%u FAULTED\n",lost);}
  record r;
  for(unsigned n=0;n<32&&xQueueReceive(eq,&r,0)==pdPASS;++n){
   observe(&state,r.event);
   if(r.event==O_ACK)marker_at=0;
   if(r.event==O_IP&&netif&&!state.fault){esp_netif_ip_info_t ip;
    esp_err_t rc=esp_netif_get_ip_info(netif,&ip);
    checked("get_ip_snapshot",rc);state.validated=rc==ESP_OK&&esp_netif_is_netif_up(netif)&&ip.ip.addr!=0;
   }
   printf("seq=%" PRIu32 " cb_us=%" PRId64 " base=%d id=%" PRId32 " core=%d task=%p attempt_at_delivery=%" PRIu32 " link=%d ip_observed=%d ip_snapshot_valid=%d state=%s gate=CLOSED source=UNKNOWN producer=UNKNOWN dhcp_elapsed_us=%" PRId64 "\n",
   state.seq,r.at,r.base,r.id,r.core,(void*)r.task,state.attempt,state.link,state.ip,state.validated,state.fault?"FAULTED":"NETWORK_UNVERIFIED",connect_at?r.at-connect_at:0);
  }
  if(marker_at&&esp_timer_get_time()-marker_at>=5000000){observe(&state,O_ERROR);marker_at=0;puts("ACK_TIMEOUT FAULTED");}
  command c;if(xQueueReceive(cq,&c,0)==pdPASS){execute(&c);wipe(&c,sizeof(c));}
  if(connect_at&&!state.ip&&esp_timer_get_time()-connect_at>=30000000){observe(&state,O_ERROR);connect_at=0;puts("DHCP_TIMEOUT FAULTED");}
  vTaskDelay(pdMS_TO_TICKS(10));
 }
}
