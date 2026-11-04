/* Reuse TGCM3 fake storage contract; actual production adapters under test. */
#define main tgcm3_regression
#include "test_tg_provision_storage.c"
#undef main
#include "s3_tg_recovery.h"
#include "s3_tg_command_worker.h"
static s3_tg_recovered_t restored;
static void blocked_recovery(void) {
    memset(&restored,0xa5,sizeof(restored));
    const unsigned writes=sets;
    assert(s3_tg_recover(&binding,&restored)!=ESP_OK);
    assert(restored.stopped && restored.cursor==0);
    const unsigned char *p=(const unsigned char *)&restored.owner;
    for(size_t i=0;i<sizeof(restored.owner);++i) assert(p[i]==0);
    assert(sets==writes); /* no repair on boot */
}
#ifndef TG_TEST_UNSAFE
static bool safety_stopped, send_fails;
static unsigned sent;
static s3_tg_buffers_t buffers;
static bool durable_pause(void *unused) {
    (void)unused;
    safety_stopped=true; /* synthetic safety controller, not Dahua */
    return s3_tg_pause_save(&binding)==ESP_OK;
}
static bool save_cursor(void *unused,uint64_t id) {
    (void)unused;return s3_tg_secure_cursor_commit(&binding,id)==ESP_OK;
}
static bool send_reply(void *unused,const char *token,const char *payload,
                       size_t n,char *out,size_t cap,size_t *written) {
    (void)unused;(void)payload;assert(n && token);
    assert(safety_stopped && s3_tg_pause_read(&binding)==ESP_OK);
    ++sent;
    if(send_fails) return false;
    const char ack[]="{\"ok\":true,\"result\":{\"message_id\":1,\"chat\":{\"id\":110001}}}";
    assert(sizeof(ack)<cap);memcpy(out,ack,sizeof(ack)-1);*written=sizeof(ack)-1;
    return true;
}
static bool run_pause(uint64_t *id) {
    const s3_tg_command_batch_t b={.count=1,.updates={{43,S3_TG_CMD_PAUSE_REQUEST}}};
    const s3_tg_command_view_t v={.monitor=S3_TG_MON_DEGRADED};
    return s3_tg_cmd_process_batch(&b,&v,(s3_tg_command_owner_t){110001,110001},
        "12345:FAKE_ONLY","110001",send_reply,NULL,durable_pause,NULL,
        save_cursor,NULL,&buffers,id);
}
static void pause_integration(void) {
    reset();sent=0;safety_stopped=send_fails=false;
    assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_OK);
    uint64_t id=42;
    set_error=true;
    assert(!run_pause(&id) && safety_stopped && sent==0 && id==42);
    set_error=false;send_fails=true;
    assert(!run_pause(&id) && sent==1 && id==42);
    assert(s3_tg_pause_read(&binding)==ESP_OK); /* ambiguous reply, durable pause */
    const unsigned writes=sets;
    send_fails=false;commit_error=true;
    assert(!run_pause(&id) && sent==2 && id==42);
    assert(sets==writes+1); /* only cursor write, pause idempotent */
    commit_error=false;
    assert(run_pause(&id) && id==43 && sent==3);
    assert(!run_pause(&id) && sent==3); /* duplicate update */
    puts("TGCM4_PAUSE_WORKER_STORAGE_INTEGRATION_PASS");
}
static void complete(void) {
    reset();
    assert(s3_tg_pause_save(&binding)==ESP_OK);
    assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_OK);
}
#endif
int main(void) {
    tgcm3_regression();
#ifdef TG_TEST_UNSAFE
    reset();blocked_recovery();
    assert(s3_tg_pause_read(&binding)==ESP_ERR_NOT_SUPPORTED);
    assert(s3_tg_pause_save(&binding)==ESP_ERR_NOT_SUPPORTED);assert_no_open();
#else
    reset();blocked_recovery(); /* power cut before credentials */
    assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    blocked_recovery(); /* after token, before cursor */
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_OK);
    blocked_recovery(); /* missing safety stop */
    assert(s3_tg_pause_save(&binding)==ESP_OK);
    const unsigned writes=sets;
    assert(s3_tg_pause_save(&binding)==ESP_OK && sets==writes);
    assert(s3_tg_recover(&binding,&restored)==ESP_OK);
    assert(restored.stopped && restored.cursor==42);
    assert(!strcmp(restored.owner.bot_token,"12345:FAKE_ONLY"));
    memset(&restored,0,sizeof(restored)); /* simulated volatile reset */
    assert(s3_tg_recover(&binding,&restored)==ESP_OK && restored.stopped);
    assert(s3_tg_secure_cursor_commit(&binding,43)==ESP_OK);
    assert(s3_tg_recover(&binding,&restored)==ESP_OK && restored.cursor==43);
    complete();owner.bytes[0]^=1;blocked_recovery();
    complete();cursor.bytes[0]^=1;blocked_recovery();
    complete();paused.bytes[0]^=1;blocked_recovery();
    complete();paused.length--;blocked_recovery();
    complete();paused.bytes[8]^=1;blocked_recovery(); /* generation */
    complete();paused.bytes[16]^=1;blocked_recovery(); /* user */
    complete();paused.bytes[24]^=1;blocked_recovery(); /* chat */
    complete();paused.bytes[32]=0;blocked_recovery(); /* stopped */
    complete();owner.present=false;blocked_recovery();
    complete();cursor.present=false;blocked_recovery();
    complete();paused.present=false;blocked_recovery();
    reset();config.verified_initial_cursor=43;
    assert(s3_tg_secure_owner_write_once(&config)==ESP_OK);
    assert(s3_tg_secure_cursor_seed_once(&binding,42)==ESP_OK);
    assert(s3_tg_pause_save(&binding)==ESP_OK);blocked_recovery();
    complete();s3_tg_cursor_binding_t other=binding;other.provisioning_generation++;
    assert(s3_tg_recover(&other,&restored)!=ESP_OK && restored.owner.bot_token[0]==0);
    other=binding;other.owner_user_id++;
    assert(s3_tg_recover(&other,&restored)!=ESP_OK);
    complete();read_error=true;blocked_recovery();
    complete();protected_init=false;opens=reads=sets=commits=0;
    blocked_recovery();assert_no_open();protected_init=true;
    reset();set_error=true;assert(s3_tg_pause_save(&binding)!=ESP_OK);
    reset();commit_error=true;assert(s3_tg_pause_save(&binding)!=ESP_OK);
    reset();commit_error=commit_even_on_error=true;
    assert(s3_tg_pause_save(&binding)!=ESP_OK && paused.present);
    reset();immediate_set=set_error=true;
    assert(s3_tg_pause_save(&binding)!=ESP_OK && paused.present);
    reset();corrupt_after_commit=true;assert(s3_tg_pause_save(&binding)!=ESP_OK);
    complete();
    for(size_t i=0;i<paused.length;++i) {
        paused.bytes[i]^=1;blocked_recovery();paused.bytes[i]^=1;
    }
    pause_integration();
    printf("TGCM4 recovery sizeof=%zu pause record=40; all corrupt bytes rejected\n",
           sizeof(restored));
#endif
    puts("TGCM4_RECOVERY_PASS");
}
