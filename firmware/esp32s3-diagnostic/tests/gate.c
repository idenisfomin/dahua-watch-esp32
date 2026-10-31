/* Host-only synchronized gate. No networking, no firmware integration. */
#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static bool open_gate;
static unsigned active;
static uint64_t epoch;
typedef struct { uint64_t epoch; bool live; } ticket;
static bool admit(ticket *t){pthread_mutex_lock(&lock);
 bool ok=open_gate&&!t->live&&active<16;
 if(ok){++active;t->epoch=epoch;t->live=true;}
 pthread_mutex_unlock(&lock);return ok;
}
static void close_gate(void){pthread_mutex_lock(&lock);open_gate=false;pthread_mutex_unlock(&lock);}
static bool reopen(void){pthread_mutex_lock(&lock);
 bool ok=!open_gate&&!active&&epoch<UINT64_MAX;
 if(ok){++epoch;open_gate=true;}
 pthread_mutex_unlock(&lock);return ok;
}
static bool complete(ticket *t){pthread_mutex_lock(&lock);
 bool valid=t->live&&t->epoch==epoch;
 if(valid){assert(active);--active;t->live=false;}
 pthread_mutex_unlock(&lock);return valid;
}
static void *worker(void *unused){(void)unused;ticket t={0};for(unsigned i=0;i<10000;++i)if(admit(&t))assert(complete(&t));return NULL;}
int main(void){
 ticket t={0};assert(reopen());assert(admit(&t));close_gate();
 assert(!reopen());assert(!admit(&(ticket){0}));assert(complete(&t));
 assert(reopen());assert(!complete(&t));close_gate();
 assert(!admit(&t));assert(reopen()); /* reverse close/admission order */
 pthread_t thread;assert(!pthread_create(&thread,NULL,worker,NULL));
 for(unsigned i=0;i<10000;++i){close_gate();(void)reopen();}
 assert(!pthread_join(thread,NULL));close_gate();assert(active==0);
 puts("GATE_PASS mutex linearization, old completion, 10000 admission/close iterations");
}
