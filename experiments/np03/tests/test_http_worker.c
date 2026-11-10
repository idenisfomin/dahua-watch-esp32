#include "../http_worker.h"
#include "../sdk_http_port.h"
#include "esp_http_client.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,#e); exit(1); } } while(0)

typedef struct {
    tp_owner owner;
    np02_gate gate;
    np03_executor worker;
} fixture;
static void setup(fixture *f) {
    *f = (fixture){0};
    CHECK(tp_init(&f->owner) == TP_OK);
    CHECK(np02_init(&f->gate,&f->owner) == NP02_OK);
    CHECK(np03_init(&f->worker,&f->gate) == NP03_OK);
    CHECK(tp_activate(&f->owner,true) == TP_OK);
}
static tp_ticket ticket(fixture *f,uint32_t owner_id) {
    tp_ticket t={0};
    CHECK(tp_start(&f->owner,owner_id,true,&t) == TP_OK);
    CHECK(np02_attach(&f->gate,t) == NP02_OK);
    CHECK(np03_bind(&f->worker,t) == NP03_OK);
    return t;
}
static void retired(fixture *f,tp_ticket t,np03_status expected) {
    CHECK(np03_worker_joined(&f->worker,t,true) == NP03_OK);
    CHECK(np03_callbacks_quiesced(&f->worker,t,true) == NP03_OK);
    CHECK(np03_publish(&f->worker,t) == expected);
}
static void in_quarantine(fixture *f) {
    CHECK(f->owner.state == TP_QUARANTINED);
    CHECK(tp_activate(&f->owner,true) == TP_QUARANTINED_RESULT);
}

typedef struct {
    int init_count, perform_count, classify_count, close_count, cleanup_count;
    int fail_init, perform_rc, close_rc, cleanup_rc;
    tp_outcome outcome;
    int handle;
    bool cleaned;
    char seq[16];
    size_t seq_len;
    np03_executor *reenter;
} fake_api;
static void seq(fake_api *a,char c) {
    CHECK(a->seq_len+1 < sizeof(a->seq));
    a->seq[a->seq_len++]=c;
    a->seq[a->seq_len]='\0';
}
static void *fake_init(void *ctx) {
    fake_api *a=ctx; CHECK(a != NULL); seq(a,'I'); ++a->init_count;
    CHECK(!a->cleaned);
    return a->fail_init ? NULL : &a->handle;
}
static int fake_perform(void *ctx,void *handle) {
    fake_api *a=ctx; CHECK(handle==&a->handle && !a->cleaned);
    seq(a,'P'); ++a->perform_count;
    if (a->reenter != NULL) {
        CHECK(np03_wifi_lost(a->reenter) == NP03_QUARANTINED);
    }
    return a->perform_rc;
}
static tp_outcome fake_classify(void *ctx,void *handle) {
    fake_api *a=ctx; CHECK(handle==&a->handle && !a->cleaned);
    seq(a,'V'); ++a->classify_count; return a->outcome;
}
static int fake_close(void *ctx,void *handle) {
    fake_api *a=ctx; CHECK(handle==&a->handle && !a->cleaned);
    seq(a,'C'); ++a->close_count; return a->close_rc;
}
static int fake_cleanup(void *ctx,void *handle) {
    fake_api *a=ctx; CHECK(handle==&a->handle && !a->cleaned);
    seq(a,'D'); ++a->cleanup_count; a->cleaned=true;
    return a->cleanup_rc;
}
static const np03_http_backend fake_backend={
    fake_init,fake_perform,fake_classify,fake_close,fake_cleanup
};
static fake_api default_api(void) {
    fake_api a={0};
    a.outcome=TP_KNOWN_SUCCESS;
    return a;
}
static void calls(fake_api *a,const char *expected) {
    CHECK(strcmp(a->seq,expected)==0);
    CHECK(a->cleanup_count<=1 && a->close_count<=1);
}
static np03_status run(fixture *f,tp_ticket t,fake_api *a) {
    return np03_run_once(&f->worker,t,&fake_backend,a);
}

/* The SDK-looking functions below are link-time mocks. All operations stay in
 * process memory; no URL is fetched and no TLS engine is initialized. */
typedef struct {
    int init_count, perform_count, close_count, cleanup_count;
    int perform_rc, close_rc, cleanup_rc, object;
    bool freed;
} sdk_mock;
static sdk_mock sdk;
static void reset_sdk(void) { sdk=(sdk_mock){0}; }
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg) {
    CHECK(cfg != NULL); ++sdk.init_count;
    return &sdk.object;
}
esp_err_t esp_http_client_perform(esp_http_client_handle_t handle) {
    CHECK(handle==&sdk.object && !sdk.freed); ++sdk.perform_count;
    return sdk.perform_rc;
}
esp_err_t esp_http_client_close(esp_http_client_handle_t handle) {
    CHECK(handle==&sdk.object && !sdk.freed); ++sdk.close_count;
    return sdk.close_rc;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t handle) {
    CHECK(handle==&sdk.object && !sdk.freed); ++sdk.cleanup_count;
    sdk.freed=true;
    return sdk.cleanup_rc;
}
static esp_http_client_config_t valid_cfg(void) {
    esp_http_client_config_t c={0};
    c.url="https://example.test/device";
    c.cert_pem="SYNTHETIC TEST ROOT - NOT A CERTIFICATE";
    c.transport_type=HTTP_TRANSPORT_OVER_SSL;
    c.disable_auto_redirect=true;
    c.max_authorization_retries=-1;
    c.timeout_ms=1500;
    return c;
}

static void x01(void) {
    fixture f; setup(&f);
    CHECK(f.worker.initialized && f.worker.gate==&f.gate);
    for(unsigned i=0;i<TP_MAX_OPS;i++)
        CHECK(f.worker.slots[i].phase==NP03_SLOT_FREE);
}
static void x02(void) {
    np03_executor e={0};
    np02_gate g={0};
    CHECK(np03_init(NULL,&g)==NP03_INVALID);
    CHECK(np03_init(&e,NULL)==NP03_INVALID);
    CHECK(np03_init(&e,&g)==NP03_INVALID);
    CHECK(np03_run_once(NULL,(tp_ticket){0},&fake_backend,NULL)==NP03_INVALID);
}
static void x03(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    CHECK(np03_init(&f.worker,&f.gate)==NP03_BLOCKED);
    CHECK(f.worker.initialized && f.owner.active_count==1);
    CHECK(tp_can_send(&f.owner,t));
}
static void x04(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    CHECK(t.owner_id==7 && f.worker.slots[0].phase==NP03_SLOT_BOUND);
}
static void x05(void) {
    fixture f; setup(&f); tp_ticket t={0};
    CHECK(tp_start(&f.owner,7,false,&t)==TP_OK);
    CHECK(np03_bind(&f.worker,t)==NP03_STALE);
    for(unsigned i=0;i<TP_MAX_OPS;i++)
        CHECK(f.worker.slots[i].phase==NP03_SLOT_FREE);
}
static void x06(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    CHECK(np03_bind(&f.worker,t)==NP03_REJECT);
    CHECK(f.worker.slots[1].phase==NP03_SLOT_FREE);
}
static void x07(void) {
    fixture f; setup(&f);
    for (uint32_t i=1;i<=TP_MAX_OPS;i++) (void)ticket(&f,i);
    tp_ticket extra={0};
    CHECK(tp_start(&f.owner,99,false,&extra)==TP_BLOCKED);
    CHECK(f.owner.active_count==TP_MAX_OPS && f.gate.active_count==TP_MAX_OPS);
}
static void x08(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    calls(&a,"IPVCD");
    CHECK(a.init_count==1 && a.perform_count==1 &&
          a.classify_count==1 && a.cleanup_count==1);
    CHECK(f.gate.jobs[0].next_stage==3);
    CHECK(np03_publish(&f.worker,t)==NP03_WAIT);
    CHECK(f.owner.active_count==1);
}
static void x09(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    CHECK(np03_publish(&f.worker,t)==NP03_WAIT);
    CHECK(np03_worker_joined(&f.worker,t,true)==NP03_BLOCKED);
    CHECK(f.owner.active_count==1 && f.owner.state==TP_ONLINE);
}
static void x10(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    retired(&f,t,NP03_PUBLISHED);
    CHECK(f.owner.active_count==0 && f.gate.active_count==0);
}
static void x11(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np03_wifi_lost(&f.worker)==NP03_OK);
    CHECK(f.owner.state==TP_DRAINING);
    retired(&f,t,NP03_DROPPED);
    CHECK(f.owner.state==TP_OFFLINE && f.owner.active_count==0);
    CHECK(tp_activate(&f.owner,true)==TP_OK && f.owner.epoch==2);
}
static void x12(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.fail_init=1;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"I"); CHECK(a.cleanup_count==0);
    in_quarantine(&f);
}
static void x13(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.perform_rc=-1;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"IPCD"); CHECK(a.classify_count==0 && a.cleanup_count==1);
    in_quarantine(&f);
}
static void x14(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.outcome=TP_AMBIGUOUS;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"IPVCD"); in_quarantine(&f);
}
static void x15(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.close_rc=-1;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"IPVCD"); CHECK(a.cleanup_rc==0 && a.cleanup_count==1);
    in_quarantine(&f);
}
static void x16(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.cleanup_rc=-1;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"IPVCD"); CHECK(a.cleanup_count==1);
    in_quarantine(&f);
}
static void x17(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(run(&f,t,&a)==NP03_REJECT);
    calls(&a,"IPVCD");
}
static void x18(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(np03_wifi_lost(&f.worker)==NP03_OK);
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"");
    in_quarantine(&f);
}
static void x19(void) {
    fixture f; setup(&f); tp_ticket old=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,old,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np03_wifi_lost(&f.worker)==NP03_OK);
    retired(&f,old,NP03_DROPPED);
    CHECK(tp_activate(&f.owner,true)==TP_OK);
    tp_ticket now=ticket(&f,8);
    fake_api b=default_api();
    CHECK(run(&f,old,&b)==NP03_STALE);
    CHECK(tp_can_send(&f.owner,now) && b.init_count==0);
}
static void x20(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7),bad=t;
    bad.owner_id=8; fake_api a=default_api();
    CHECK(run(&f,bad,&a)==NP03_STALE);
    bad=t; ++bad.serial;
    CHECK(np03_worker_joined(&f.worker,bad,true)==NP03_STALE);
    CHECK(a.init_count==0 && tp_can_send(&f.owner,t));
}
static void x21(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np03_worker_joined(&f.worker,t,false)==NP03_QUARANTINED);
    in_quarantine(&f);
}
static void x22(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np03_worker_joined(&f.worker,t,true)==NP03_OK);
    CHECK(np03_callbacks_quiesced(&f.worker,t,false)==NP03_QUARANTINED);
    in_quarantine(&f);
}
static void x23(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,t,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np03_callbacks_quiesced(&f.worker,t,true)==NP03_BLOCKED);
    CHECK(np03_publish(&f.worker,t)==NP03_WAIT);
}
static void x24(void) {
    reset_sdk(); const np03_http_backend *p=np03_sdk_http_backend();
    esp_http_client_config_t c=valid_cfg();
    c.url=NULL; CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.url="http://example.test";
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.skip_cert_common_name_check=true;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.cert_pem=NULL;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.is_async=true;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.disable_auto_redirect=false;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.max_authorization_retries=0;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.transport_type=HTTP_TRANSPORT_OVER_TCP;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.timeout_ms=0;
    CHECK(p->init(&c)==NULL);
    CHECK(sdk.init_count==0);
}
static void x25(void) {
    reset_sdk(); const np03_http_backend *p=np03_sdk_http_backend();
    esp_http_client_config_t c=valid_cfg();
    void *handle=p->init(&c);
    CHECK(handle==&sdk.object && sdk.init_count==1);
    CHECK(p->close(&c,handle)==0);
    CHECK(p->cleanup(&c,handle)==0);
    CHECK(sdk.close_count==1 && sdk.cleanup_count==1);
}
static void x26(void) {
    reset_sdk(); fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    esp_http_client_config_t c=valid_cfg();
    CHECK(np03_run_once(&f.worker,t,np03_sdk_http_backend(),&c)==NP03_QUARANTINED);
    CHECK(sdk.init_count==1 && sdk.perform_count==1 &&
          sdk.close_count==1 && sdk.cleanup_count==1);
    in_quarantine(&f);
}
static void x27(void) {
    reset_sdk(); const np03_http_backend *p=np03_sdk_http_backend();
    esp_http_client_config_t c=valid_cfg();
    void *h=p->init(&c);
    CHECK(p->perform(&c,h)==0);
    CHECK(p->close(&c,h)==0);
    CHECK(p->cleanup(&c,h)==0);
    CHECK(sdk.init_count==1 && sdk.perform_count==1 &&
          sdk.close_count==1 && sdk.cleanup_count==1);
}
static void x28(void) {
    fixture f; setup(&f); tp_ticket old=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,old,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    CHECK(np03_wifi_lost(&f.worker)==NP03_OK);
    retired(&f,old,NP03_DROPPED);
    CHECK(tp_activate(&f.owner,true)==TP_OK);
    tp_ticket now=ticket(&f,7);
    CHECK(np03_bind(&f.worker,old)==NP03_STALE);
    CHECK(np03_publish(&f.worker,old)==NP03_STALE);
    CHECK(tp_can_send(&f.owner,now));
}
static void x29(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api();
    np03_http_backend broken=fake_backend;
    broken.cleanup=NULL;
    CHECK(np03_run_once(&f.worker,t,&broken,&a)==NP03_QUARANTINED);
    calls(&a,"");
    in_quarantine(&f);
}
static void x30(void) {
    fixture f; setup(&f); tp_ticket old=ticket(&f,7);
    fake_api a=default_api();
    CHECK(run(&f,old,&a)==NP03_AWAIT_EXTERNAL_PROOFS);
    retired(&f,old,NP03_PUBLISHED);
    tp_ticket now=ticket(&f,7);
    CHECK(np03_worker_joined(&f.worker,old,true)==NP03_STALE);
    CHECK(np03_callbacks_quiesced(&f.worker,old,true)==NP03_STALE);
    CHECK(f.owner.active_count==1 && tp_can_send(&f.owner,now));
    calls(&a,"IPVCD");
}

/* Security-review supplements, added AFTER frozen oracle X01-X32. */
static void r33(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.reenter=&f.worker;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"IPCD");
    CHECK(a.close_count==1 && a.cleanup_count==1);
    in_quarantine(&f);
}
static void r34(void) {
    fixture f; setup(&f); tp_ticket t=ticket(&f,7);
    fake_api a=default_api(); a.outcome=(tp_outcome)99;
    CHECK(run(&f,t,&a)==NP03_QUARANTINED);
    calls(&a,"IPVCD");
    in_quarantine(&f);
}
static esp_err_t synthetic_bundle(void *p) { (void)p; return ESP_OK; }
static void r35(void) {
    reset_sdk();
    const np03_http_backend *p=np03_sdk_http_backend();
    esp_http_client_config_t c=valid_cfg();
    c.common_name="unexpected.override";
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.event_handler=&sdk.object;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.keep_alive_enable=true;
    CHECK(p->init(&c)==NULL);
    c=valid_cfg(); c.timeout_ms=10001;
    CHECK(p->init(&c)==NULL);
    CHECK(sdk.init_count==0);
    c=valid_cfg(); c.cert_pem=NULL; c.crt_bundle_attach=synthetic_bundle;
    void *handle=p->init(&c);
    CHECK(handle==&sdk.object);
    CHECK(p->cleanup(&c,handle)==0);
    CHECK(sdk.init_count==1 && sdk.cleanup_count==1);
}

typedef void (*test_case)(void);
int main(void) {
    test_case tests[]={
        x01,x02,x03,x04,x05,x06,x07,x08,x09,x10,
        x11,x12,x13,x14,x15,x16,x17,x18,x19,x20,
        x21,x22,x23,x24,x25,x26,x27,x28,x29,x30
    };
    for (unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);++i) {
        reset_sdk();
        tests[i]();
        printf("X%02u PASS\n",i+1);
    }
    r33(); puts("R33 PASS");
    r34(); puts("R34 PASS");
    r35(); puts("R35 PASS");
    puts("30 frozen C oracle scenarios + 3 security-review scenarios PASS; X31/X32 separate");
    return 0;
}
