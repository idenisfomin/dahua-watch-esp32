#include <assert.h>
#include <stdlib.h>
#include <pthread.h>
/* Include the real firmware TU to inspect private invariants. No logic copy. */
#include "../../main/controller.c"
extern unsigned calls,fail_at,connect_calls,stop_calls;
extern int64_t mock_time;
static void send(const char *s){command c={0};assert(strlen(s)<sizeof(c.line));strcpy(c.line,s);submit(&c);for(unsigned i=0;i<sizeof(c);++i)assert(((unsigned char*)&c)[i]==0);controller_pump();}
static void setup(void){assert(controller_boot());send("ARM TEST\n");send("JOIN fixture-test fixture-password\n");assert(started&&!state.fault);}
static void event(obs_event e){record r={.event=e};assert(xQueueSend(eq,&r,0)==pdPASS);controller_pump();}
static void no_resume(void){unsigned before=calls;send("ARM TEST\n");send("JOIN fixture-test fixture-password\n");send("CONNECT\n");send("STOP\n");assert(calls==before&&state.fault);}
static void *increments(void *unused){(void)unused;for(unsigned i=0;i<10000;++i)count_drop();return NULL;}
static void *events_thread(void *unused){(void)unused;for(unsigned i=0;i<10000;++i)callback(NULL,IP_EVENT,IP_EVENT_STA_LOST_IP,NULL);return NULL;}
static void *commands_thread(void *unused){(void)unused;for(unsigned i=0;i<10000;++i){command c={0};strcpy(c.line,"UNKNOWN\n");submit(&c);}return NULL;}
int main(int argc,char **argv){assert(argc==2);unsigned n=(unsigned)strtoul(argv[1],NULL,10);
 if(n>=1&&n<=16){fail_at=n;bool boot=controller_boot();if(boot){send("ARM TEST\n");send("JOIN fixture-test fixture-password\n");}assert(state.fault);if(eq&&cq){if(eq)callback(NULL,IP_EVENT,IP_EVENT_STA_GOT_IP,NULL);no_resume();}return 0;}
 if(n>=20&&n<=25){setup();if(n==25||n==21)send("CONNECT\n");fail_at=calls+1;
  const char *cmd=n==20?"CONNECT\n":n==21?"DISCONNECT\n":n==22?"STOP\n":n==23?"DHCP_STOP\n":"MARK\n";
  if(n==25)event(O_IP);else send(cmd);
  assert(state.fault&&error_count==1);no_resume();return 0;}
 if(n==30){assert(controller_boot());unsigned base=calls;send("CONNECT\n");send("JOIN fixture-test fixture-password\n");assert(calls==base);send("ARM TEST\n");
 const char *bad[]={"\n","UNKNOWN\n","JOIN\n","JOIN  fixture-password\n","JOIN fixture-test short\n","JOIN fixture-test fixture-password extra\n","JOIN fixture-test\tfixture-password\n","JOIN fixture-test fixture-password\r\n","ARM TEST extra\n"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i)send(bad[i]);
 send("JOIN xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx fixture-password\n");
 char longpass[100];memset(longpass,'x',sizeof(longpass));memcpy(longpass,"JOIN x ",7);longpass[72]='\n';longpass[73]=0;send(longpass);
 command c;memset(&c,'x',sizeof(c));submit(&c);controller_pump();assert(calls==base&&!initialized);
 send("JOIN fixture-test fixture-password\n");base=calls;send("JOIN fixture-test fixture-password\n");assert(calls==base);send("CONNECT\n");base=calls;send("CONNECT\n");assert(calls==base);send("STOP\n");base=calls;send("STOP\n");send("CONNECT\n");assert(calls==base&&stop_calls==1);return 0;}
 setup();
 if(n==31){send("CONNECT\n");send("DISCONNECT\n");event(O_IP);assert(!state.ip&&!state.validated);send("CONNECT\n");assert(connect_calls==1);event(O_DISCONNECTED);send("CONNECT\n");assert(connect_calls==2);event(O_IP);assert(state.validated);send("STOP\n");event(O_IP);assert(!state.ip&&!state.validated);return 0;}
 if(n==32){send("CONNECT\n");mock_time=29999999;controller_pump();assert(!state.fault);mock_time=30000000;event(O_IP);assert(state.fault);no_resume();return 0;}
 if(n==33){send("MARK\n");mock_time=4999999;controller_pump();assert(!state.fault);mock_time=5000000;event(O_ACK);assert(state.fault);no_resume();return 0;}
 if(n==34){pthread_t t[4];for(unsigned i=0;i<4;++i)assert(!pthread_create(&t[i],NULL,increments,NULL));for(unsigned i=0;i<4;++i)assert(!pthread_join(t[i],NULL));assert(atomic_load(&dropped)==40000);atomic_store(&dropped,UINT32_MAX-1);count_drop();count_drop();assert(atomic_load(&dropped)==UINT32_MAX);controller_pump();assert(state.fault);return 0;}
 if(n==35){for(unsigned i=0;i<40;++i)callback(NULL,IP_EVENT,IP_EVENT_STA_LOST_IP,NULL);assert(atomic_load(&dropped)==8);controller_pump();assert(state.fault);no_resume();return 0;}
 if(n==36){for(unsigned i=0;i<5;++i){command c={0};strcpy(c.line,"CONNECT\n");submit(&c);}assert(atomic_load(&dropped)==1);controller_pump();assert(state.fault&&connect_calls==0);no_resume();return 0;}
 if(n==37){state.seq=UINT32_MAX;event(O_IP);assert(state.fault&&!state.ip);no_resume();return 0;}
 if(n==38){unsigned before=calls;assert(!controller_boot());assert(calls==before);event(O_LOST);event(O_CONNECTED);event(O_CONNECTED);event(O_DISCONNECTED);event(O_DISCONNECTED);assert(!state.ip&&!state.link);send("CONNECT\n");event(O_IP);assert(state.validated);event(O_IP);send("DISCONNECT\n");event(O_DISCONNECTED);send("STOP\n");assert(stop_calls==1);return 0;}
 if(n==39){for(unsigned i=0;i<10000;++i){event(O_LOST);event(O_DISCONNECTED);}assert(!state.fault&&state.seq==20000);return 0;}
 if(n==40){pthread_t a,b;assert(!pthread_create(&a,NULL,events_thread,NULL));assert(!pthread_create(&b,NULL,commands_thread,NULL));for(unsigned i=0;i<10000;++i)controller_pump();assert(!pthread_join(a,NULL));assert(!pthread_join(b,NULL));controller_pump();assert(connect_calls==0);return 0;}
 if(n==41){
  for(unsigned i=0;i<200;++i)input_byte('x');
  input_byte(-1);
  const char *suffix="STOP\n";while(*suffix)input_byte(*suffix++);
  controller_pump();assert(stop_calls==0);
  const char *part="CON";while(*part)input_byte(*part++);input_byte(-1);
  part="NECT\n";while(*part)input_byte(*part++);
  controller_pump();assert(connect_calls==1);
  for(unsigned i=0;i<sizeof(input_frame);++i)assert(((unsigned char*)&input_frame)[i]==0);
  return 0;
 }
 assert(!"unknown scenario");
}
