#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include <inttypes.h>
#include "observer.h"
#include "controller.h"
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "dropped requires lock-free atomic uint");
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
static bool connecting,disconnecting,marker_pending;
static void count_drop(void){
 unsigned v=atomic_load(&dropped);
 while(v!=UINT32_MAX&&!atomic_compare_exchange_weak(&dropped,&v,v+1)){}
}
static void wipe(void *p,size_t n){volatile unsigned char *s=p;while(n--)*s++=0;}
typedef struct { const char *api; int rc; int64_t at; uint32_t attempt; } error_record;
static error_record errors[16];
static unsigned error_count,error_lost;
static bool checked(const char *name,esp_err_t rc){
 printf("call=%s rc=%d observed_us=%" PRId64 " attempt=%" PRIu32 "\n",name,rc,esp_timer_get_time(),state.attempt);
 if(rc!=ESP_OK){
  if(error_count<16)errors[error_count++]=(error_record){name,rc,esp_timer_get_time(),state.attempt};
  else if(error_lost!=UINT32_MAX)++error_lost;
  observe(&state,O_ERROR);
 }
 if(atomic_load(&dropped))observe(&state,O_ERROR);
 return rc==ESP_OK&&!state.fault;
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
 if(xQueueSend(eq,&r,0)!=pdPASS)count_drop();
}
static void submit(command *c){if(xQueueSend(cq,c,0)!=pdPASS)count_drop();wipe(c,sizeof(*c));}
/* Preserve discard state across nonblocking UART EOF/partial reads. */
static command input_frame;
static unsigned input_used;
static bool discard_line;
static void input_byte(int ch){
 if(ch<0)return;
 if(ch=='\n'){
  if(!discard_line&&input_used<sizeof(input_frame.line)-1){
   input_frame.line[input_used++]='\n';input_frame.line[input_used]=0;
   submit(&input_frame);
  }
  wipe(&input_frame,sizeof(input_frame));input_used=0;discard_line=false;
 }else if(!discard_line){
  if(input_used>=sizeof(input_frame.line)-2){discard_line=true;wipe(&input_frame,sizeof(input_frame));}
  else input_frame.line[input_used++]=(char)ch;
 }
}
static void input(void *unused){
 (void)unused;
 for(;;){
  for(unsigned i=0;i<64;++i){int ch=getchar();if(ch==EOF){clearerr(stdin);break;}input_byte(ch);}
  vTaskDelay(pdMS_TO_TICKS(20));
 }
}
static void execute(command *c){
 if(atomic_load(&dropped))observe(&state,O_ERROR);
 if(state.fault)return;
 size_t len=strnlen(c->line,sizeof(c->line));
 if(!len||len==sizeof(c->line)||c->line[len-1]!='\n')return;
 if(!strcmp(c->line,"ARM TEST\n")){armed=true;puts("armed test-only; radio remains off");return;}
 if(!armed||state.fault)return;
 if(!strncmp(c->line,"JOIN ",5)&&!initialized){
  char ssid[33]={0},pass[64]={0};
  const char *start=c->line+5,*sep=strchr(start,' ');
  if(!sep)return;
  size_t sn=(size_t)(sep-start),pn=len-(size_t)(sep-c->line)-2;
  if(!sn||sn>32||pn<8||pn>63)return;
  for(size_t i=5;i<len-1;++i)
   if((c->line+i!=sep)&&(c->line[i]<33||c->line[i]>126))return;
  memcpy(ssid,start,sn);memcpy(pass,sep+1,pn);
  initialized=true;
  esp_netif_config_t nc=ESP_NETIF_DEFAULT_WIFI_STA();
  netif=esp_netif_new(&nc);
  bool ok=checked("netif_new",netif?ESP_OK:ESP_ERR_NO_MEM);
  if(ok)ok=checked("attach",esp_netif_attach_wifi_station(netif));
  if(ok)ok=checked("default_handlers",esp_wifi_set_default_wifi_sta_handlers());
  wifi_init_config_t ic=WIFI_INIT_CONFIG_DEFAULT();ic.nvs_enable=0;
  if(ok)ok=checked("wifi_init",esp_wifi_init(&ic));
  if(ok)ok=checked("storage_RAM",esp_wifi_set_storage(WIFI_STORAGE_RAM));
  if(ok)ok=checked("mode_STA",esp_wifi_set_mode(WIFI_MODE_STA));
  wifi_config_t cfg={0};memcpy(cfg.sta.ssid,ssid,strlen(ssid));memcpy(cfg.sta.password,pass,strlen(pass));
  cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;cfg.sta.pmf_cfg.capable=true;
  wipe(ssid,sizeof(ssid));wipe(pass,sizeof(pass));
  if(ok)ok=checked("config",esp_wifi_set_config(WIFI_IF_STA,&cfg));
  wipe(&cfg,sizeof(cfg));
  if(ok){started=checked("start",esp_wifi_start());}
 }else if(!strcmp(c->line,"CONNECT\n")&&started&&!connecting&&!disconnecting&&!state.ip){
  if(state.attempt==UINT32_MAX){observe(&state,O_ERROR);return;}
  ++state.attempt;state.ip=state.validated=false;connect_at=esp_timer_get_time();connecting=true;
  checked("connect",esp_wifi_connect());
 }else if(!strcmp(c->line,"DISCONNECT\n")&&started&&!disconnecting&&(connecting||state.ip||state.link)){
  connecting=false;disconnecting=true;state.link=state.ip=state.validated=false;checked("disconnect",esp_wifi_disconnect());
 }else if(!strcmp(c->line,"MARK\n")&&!marker_pending&&started){
  marker_at=esp_timer_get_time();marker_pending=true;
  checked("marker_post_NOT_quiescence",esp_event_post(DIAG_MARKER,0,NULL,0,0));
 }else if(!strcmp(c->line,"DHCP_STOP\n")&&netif&&started){
  connecting=false;state.ip=state.validated=false;checked("dhcp_stop",esp_netif_dhcpc_stop(netif));
 }else if(!strcmp(c->line,"STOP\n")&&started){
  connecting=false;disconnecting=false;state.link=state.ip=state.validated=false;
  if(checked("stop",esp_wifi_stop()))started=false;
  /* No destroy/unregister: targets live until reboot, avoid partial free. */
 }
}
static bool boot_used;
bool controller_boot(void){
 if(boot_used)return false;
 boot_used=true;
 esp_log_level_set("*",ESP_LOG_NONE); /* suppress SDK network identity logs */
 eq=xQueueCreateStatic(32,sizeof(record),eq_bytes,&eq_storage);
 cq=xQueueCreateStatic(4,sizeof(command),cq_bytes,&cq_storage);
 if(!eq||!cq){checked(eq?"queue_command":"queue_event",ESP_ERR_NO_MEM);return false;}
 if(!checked("netif_init",esp_netif_init())||!checked("event_loop",esp_event_loop_create_default()))return false;
 if(!checked("register_wifi",esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,callback,NULL,&wh)))return false;
 if(!checked("register_ip",esp_event_handler_instance_register(IP_EVENT,ESP_EVENT_ANY_ID,callback,NULL,&ih)))return false;
 if(!checked("register_marker",esp_event_handler_instance_register(DIAG_MARKER,0,callback,NULL,&mh)))return false;
 puts("MODE A passive; TRANSPORT_DISABLED; source_time=UNKNOWN producer=UNKNOWN. Test-only UART commands; no echo.");
 if(xTaskCreate(input,"diag_input",4096,NULL,3,NULL)!=pdPASS){checked("input_task_create",ESP_ERR_NO_MEM);return false;}
 return true;
}
/* Owner-only phase filter. Eligibility is NOT event source correlation.
 * initialized is never reset: started=false after STOP cannot be restarted.
 * Keep duplicate CONNECTED in a permitted session, including after LOST_IP. */
static bool phase_allows(obs_event event){
 if(state.fault)return false;
 if(event==O_CONNECTED)
  return started&&!disconnecting&&(connecting||state.link||state.validated);
 if(event==O_IP)
  return started&&!disconnecting&&(connecting||state.validated);
 return true;
}
void controller_pump(void){
  if(marker_pending&&esp_timer_get_time()-marker_at>=5000000){checked("ACK_TIMEOUT",ESP_ERR_TIMEOUT);marker_pending=false;}
  if(connecting&&esp_timer_get_time()-connect_at>=30000000){checked("DHCP_TIMEOUT",ESP_ERR_TIMEOUT);connecting=false;}
  unsigned lost=atomic_load(&dropped);if(lost&&!state.fault){observe(&state,O_ERROR);printf("lost=%u FAULTED\n",lost);}
  record r;
  for(unsigned n=0;n<32&&xQueueReceive(eq,&r,0)==pdPASS;++n){
   bool allowed=phase_allows(r.event);
   /* Count every observation, but mutate flags only for eligible events. */
   observe(&state,allowed?r.event:O_IGNORED);
   if(r.event==O_ACK)marker_pending=false;
   if(r.event==O_DISCONNECTED){connecting=false;disconnecting=false;}
   if(r.event==O_STOP){started=false;connecting=false;disconnecting=false;}
   if(r.event==O_IP&&allowed&&state.ip&&netif&&!state.fault){esp_netif_ip_info_t ip;
    esp_err_t rc=esp_netif_get_ip_info(netif,&ip);
    checked("get_ip_snapshot",rc);connecting=false;state.validated=!state.fault&&rc==ESP_OK&&esp_netif_is_netif_up(netif)&&ip.ip.addr!=0;
   }
   printf("seq=%" PRIu32 " cb_us=%" PRId64 " base=%d id=%" PRId32 " core=%d task=%p event=%d phase_allowed=%d attempt_at_delivery=%" PRIu32 " link=%d ip_observed=%d ip_snapshot_valid=%d state=%s gate=CLOSED source=UNKNOWN producer=UNKNOWN dropped=%u error_records_lost=%u dhcp_elapsed_us=%" PRId64 "\n",
   state.seq,r.at,r.base,r.id,r.core,(void*)r.task,(int)r.event,allowed,state.attempt,state.link,state.ip,state.validated,state.fault?"FAULTED":"NETWORK_UNVERIFIED",atomic_load(&dropped),error_lost,connect_at?r.at-connect_at:0);
  }
  command c;if(xQueueReceive(cq,&c,0)==pdPASS){execute(&c);wipe(&c,sizeof(c));}
}
