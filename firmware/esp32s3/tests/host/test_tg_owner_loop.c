#include "s3_tg_owner_loop.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char valid_token[]="12345:FAKE_ONLY";
static const char private_chat[]="110001";
static const char ack[]=
    "{\"ok\":true,\"result\":{\"message_id\":42,\"chat\":{\"id\":110001}}}";
static const char json_one[]=
    "{\"ok\":true,\"result\":[{\"update_id\":11,"
    "\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
    "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/status\"}}]}";
static const char json_pause[]=
    "{\"ok\":true,\"result\":[{\"update_id\":11,"
    "\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
    "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/pause\"}}]}";
static const char json_two[]=
    "{\"ok\":true,\"result\":[{\"update_id\":11,"
    "\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
    "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/status\"}},"
    "{\"update_id\":12,"
    "\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
    "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/users\"}}]}";

typedef struct {
    bool network_ok, fail_get, fail_post, fail_read, fail_commit;
    bool fail_view, fail_pause, net_flip_after_get, net_flip_after_post, lie_commit;
    uint64_t epoch, stored;
    const char *body;
    unsigned fetches, messages, commits, reads, pauses;
} mock_t;
static mock_t mock;
static s3_tg_owner_loop_t runner;
static s3_tg_owner_workspace_t scratch;

static bool network(void *o,uint64_t *epoch)
{
    mock_t *m=o;
    if (!m->network_ok) return false;
    *epoch=m->epoch;
    return true;
}
static bool fetch(void *o,const char *tok,uint64_t cursor,
                  char *response,size_t cap,size_t *len)
{
    mock_t *m=o;
    assert(strcmp(tok,valid_token)==0 && cursor==m->stored && cap==8192);
    ++m->fetches;
    if (m->fail_get) return false;
    assert(m->body);
    size_t n=strlen(m->body);
    assert(n<cap);
    memcpy(response,m->body,n);
    *len=n;
    if(m->net_flip_after_get) ++m->epoch;
    return true;
}
static bool post(void *o,const char *tok,const char *json,size_t n,
                 char *response,size_t cap,size_t *len)
{
    mock_t *m=o;
    assert(strcmp(tok,valid_token)==0 && n>0U);
    assert(strstr(json,"\"chat_id\":110001")!=NULL);
    ++m->messages;
    if (m->fail_post) return false;
    if (m->net_flip_after_post) ++m->epoch;
    const size_t k=strlen(ack);
    assert(k<cap);memcpy(response,ack,k);*len=k;
    return true;
}
static bool read_cursor(void *o,uint64_t *cursor)
{
    mock_t *m=o;
    ++m->reads;
    if (m->fail_read) return false;
    *cursor=m->stored;
    return true;
}
static bool commit(void *o,uint64_t id)
{
    mock_t *m=o;
    ++m->commits;
    if (m->fail_commit) return false;
    assert(id>m->stored);
    if (!m->lie_commit) m->stored=id;
    return true;
}
static bool view(void *o,s3_tg_command_view_t *v)
{
    mock_t *m=o;
    if (m->fail_view) return false;
    *v=(s3_tg_command_view_t){.monitor=S3_TG_MON_DEGRADED};
    return true;
}
static bool pause(void *o)
{
    mock_t *m=o;++m->pauses;
    return !m->fail_pause;
}

static void reset(void)
{
    memset(&mock,0,sizeof(mock));
    mock.network_ok=true;
    mock.epoch=3U;
    mock.stored=10U;
    mock.body=json_one;
    memset(&scratch,0xa5,sizeof(scratch));
    const s3_tg_owner_config_t cfg={
        .network=network,.fetch=fetch,.post=post,
        .read_cursor=read_cursor,.commit_cursor=commit,
        .read_view=view,.durable_pause=pause,.context=&mock,
        .owner={110001,110001},.token=valid_token,.chat_id=private_chat
    };
    assert(s3_tg_owner_loop_init(&runner,&cfg,&scratch));
    assert(scratch.inbound[0]==0 && !runner.blocked);
}
static void processed(void)
{
    reset();mock.body=json_two;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_PROCESSED);
    assert(mock.fetches==1 && mock.messages==2 &&
           mock.commits==2 && mock.stored==12);
    assert(s3_tg_owner_loop_tick(&runner,200)==S3_TG_OWNER_WAIT);
    mock.body="{\"ok\":true,\"result\":[]}";
    assert(s3_tg_owner_loop_tick(&runner,2100)==S3_TG_OWNER_IDLE);
    assert(mock.stored==12 && mock.fetches==2);
    puts("T21_T22_TWO_UPDATES_AND_IDEMPOTENT_WAIT_PASS");
}
static void unauthorized_and_replay(void)
{
    reset();
    mock.body=
      "{\"ok\":true,\"result\":[{\"update_id\":11,"
      "\"message\":{\"chat\":{\"id\":999,\"type\":\"private\"},"
      "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/pause\"}}]}";
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_PROCESSED);
    assert(mock.messages==0 && mock.pauses==0 && mock.stored==11);
    s3_tg_owner_loop_t reboot;
    const s3_tg_owner_config_t cfg=runner.config;
    assert(s3_tg_owner_loop_init(&reboot,&cfg,&scratch));
    mock.body=json_one; /* replay 11 already persisted */
    assert(s3_tg_owner_loop_tick(&reboot,100)==S3_TG_OWNER_IDLE);
    assert(mock.messages==0 && mock.stored==11);
    puts("T23_T28_REPLAY_AFTER_REBOOT_NO_ACTION_PASS");
}
static void network_failure(void)
{
    reset();
    mock.network_ok=false;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_WAIT);
    assert(mock.fetches==0 && mock.stored==10);
    mock.network_ok=true;
    assert(s3_tg_owner_loop_tick(&runner,1000)==S3_TG_OWNER_WAIT);
    assert(s3_tg_owner_loop_tick(&runner,5100)==S3_TG_OWNER_PROCESSED);
    assert(mock.stored==11);
    reset();
    mock.net_flip_after_get=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_WAIT);
    assert(mock.messages==0 && mock.stored==10);
    mock.net_flip_after_get=false;
    assert(s3_tg_owner_loop_tick(&runner,5100)==S3_TG_OWNER_PROCESSED);
    assert(mock.messages==1 && mock.stored==11);
    reset();mock.fail_post=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_WAIT);
    assert(mock.commits==0 && mock.stored==10);
    mock.fail_post=false;
    assert(s3_tg_owner_loop_tick(&runner,5100)==S3_TG_OWNER_PROCESSED);
    assert(mock.stored==11);
    reset();
    mock.net_flip_after_post=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_WAIT);
    assert(mock.messages==1 && mock.stored==10 && mock.commits==0);
    mock.net_flip_after_post=false;
    assert(s3_tg_owner_loop_tick(&runner,5100)==S3_TG_OWNER_PROCESSED);
    assert(mock.messages==2 && mock.stored==11 && mock.commits==1);
    puts("T24_NETWORK_EPOCH_AND_POST_FAIL_RETRY_PASS");
}
static void faults(void)
{
    reset();mock.body="{ broken";
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.stored==10 && mock.messages==0);
    assert(s3_tg_owner_loop_tick(&runner,5100)==S3_TG_OWNER_FAULT);
    reset();mock.fail_read=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.fetches==0);
    reset();mock.fail_commit=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.commits==1 && mock.stored==10);
    reset();mock.lie_commit=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.commits==1 && mock.stored==10);
    reset();mock.stored=0;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.fetches==0);
    reset();mock.body="{\"ok\":true,\"result\":[]}";
    assert(s3_tg_owner_loop_tick(&runner,200)==S3_TG_OWNER_IDLE);
    assert(s3_tg_owner_loop_tick(&runner,199)==S3_TG_OWNER_FAULT);
    puts("T25_T26_INVALID_READ_COMMIT_AND_MONOTONIC_TIME_FAULT_PASS");
}
static void pause_is_durable_or_blocked(void)
{
    reset();mock.body=json_pause;mock.fail_pause=true;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.pauses==1 && mock.messages==0 && mock.stored==10);
    reset();mock.body=json_pause;
    runner.config.durable_pause=NULL;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_FAULT);
    assert(mock.pauses==0 && mock.messages==0 && mock.stored==10);
    reset();mock.body=json_pause;
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_PROCESSED);
    assert(mock.pauses==1 && mock.messages==1 && mock.stored==11);
    puts("T27_PAUSE_REQUIRES_DURABLE_CALLBACK_PASS");
}
static void preflight(void)
{
    reset();
    s3_tg_owner_config_t bad=runner.config;
    bad.token="not_token";
    assert(!s3_tg_owner_loop_init(&runner,&bad,&scratch));
    assert(s3_tg_owner_loop_tick(&runner,100)==S3_TG_OWNER_UNCONFIGURED);
    bad.token=valid_token;
    bad.chat_id="999";
    assert(!s3_tg_owner_loop_init(&runner,&bad,&scratch));
    bad=runner.config; /* cleared by failed init; reconstruct */
    reset();
    bad=runner.config;
    bad.commit_cursor=NULL;
    assert(!s3_tg_owner_loop_init(&runner,&bad,&scratch));
    puts("T21_INVALID_OWNER_TOKEN_OR_COMMIT_PREVENTS_IO_PASS");
}
int main(void)
{
    processed();unauthorized_and_replay();network_failure();
    faults();pause_is_durable_or_blocked();preflight();
    puts("S3_TGCM2_OWNER_LOOP_HOST_ALL_PASS");
}
