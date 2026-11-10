#include "../drain.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
static p2_drain opened(void){p2_drain d={0};d_init(&d);assert(!d_open(&d,false,0));assert(d_open(&d,true,0));return d;}
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static p2_drain shared;
static unsigned accepted,retired;
static void *admissions(void *unused){(void)unused;for(unsigned i=0;i<10000;++i){d_ticket t;pthread_mutex_lock(&lock);bool was_open=shared.state==D_OPEN;bool ok=d_admit(&shared,&t,0);if(ok){assert(was_open);++accepted;}assert(shared.active==accepted-retired);pthread_mutex_unlock(&lock);if(ok){pthread_mutex_lock(&lock);d_complete(&shared,t,true,0);++retired;assert(shared.active==accepted-retired);pthread_mutex_unlock(&lock);}}return NULL;}
static void *revocations(void *unused){(void)unused;for(unsigned i=0;i<10000;++i){pthread_mutex_lock(&lock);d_revoke(&shared,0);d_ticket rejected;assert(!d_admit(&shared,&rejected,0));assert(shared.active==accepted-retired);(void)d_open(&shared,true,0);assert(shared.active<=P2_SLOTS);pthread_mutex_unlock(&lock);}return NULL;}
int main(void){
 p2_drain early={0};d_error(&early);d_init(&early);assert(early.state==D_BLOCKED);
 for(unsigned i=0;i<10000;++i){p2_drain d=opened();d_ticket t,c;
  if(i%3==0){d_revoke(&d,0);assert(!d_admit(&d,&t,0));}
  else{assert(d_admit(&d,&t,0));if(i%3==1)d_complete(&d,t,true,0);
   d_revoke(&d,0);assert(!d_admit(&d,&c,0));
   if(i%3==2){assert(d_cancel_next(&d,&c,0));assert(c.serial==t.serial);assert(!d_cancel_next(&d,&c,0));assert(d.active==1);d_complete(&d,t,true,0);}
   d_complete(&d,t,true,0);
  }
  assert(d.state==D_DRAINED&&d.active==0);
 }
 p2_drain d=opened();d_ticket a,b,c;
 assert(d_admit(&d,&a,0));d_complete(&d,a,true,0);assert(d_admit(&d,&b,0));
 d_complete(&d,a,true,0);assert(d.active==1);d_revoke(&d,0);d_complete(&d,b,true,0);
 assert(d_open(&d,true,0));assert(d_admit(&d,&c,0));d_complete(&d,b,true,0);assert(d.active==1);
 d_revoke(&d,0);uint64_t due=d.due;d_revoke(&d,1);assert(d.due==due);
 d_complete(&d,c,true,5000);assert(d.state==D_BLOCKED&&d.active==1);assert(!d_open(&d,true,5000));
 d=opened();assert(d_admit(&d,&a,0));d_revoke(&d,0);d_complete(&d,a,false,1);assert(d.state==D_BLOCKED);
 d=opened();assert(d_admit(&d,&a,0));d_revoke(&d,0);d_error(&d);assert(!d_cancel_next(&d,&b,1)&&d.state==D_BLOCKED);
 d=opened();assert(d_admit(&d,&a,0));d_revoke(&d,0);d_tick(&d,5000);assert(d.state==D_BLOCKED);
 d=opened();for(unsigned i=0;i<8;++i)assert(d_admit(&d,&a,0));assert(!d_admit(&d,&a,0)&&d.active==8);
 d=opened();d.serial=UINT64_MAX;assert(!d_admit(&d,&a,0)&&d.state==D_BLOCKED);
 d=(p2_drain){0};d_init(&d);d.epoch=UINT64_MAX;assert(!d_open(&d,true,0)&&d.state==D_BLOCKED);
 d=opened();d_revoke(&d,UINT64_MAX);assert(d.state==D_BLOCKED);
 d=opened();d_tick(&d,10);d_tick(&d,9);assert(d.state==D_BLOCKED);
 d=opened();d_init(&d);assert(d.state==D_BLOCKED);
 shared=opened();pthread_t x,y;assert(!pthread_create(&x,NULL,admissions,NULL));assert(!pthread_create(&y,NULL,revocations,NULL));assert(!pthread_join(x,NULL));assert(!pthread_join(y,NULL));
 d_revoke(&shared,0);assert(shared.state==D_DRAINED&&shared.active==0&&accepted==retired);
 printf("P2_DRAIN_PASS repeated_schedules=10000 distinct_orders=3 pthread_commands=20000 drain_bytes=%zu; no SDK cancellation proof\n",sizeof(d));
}
