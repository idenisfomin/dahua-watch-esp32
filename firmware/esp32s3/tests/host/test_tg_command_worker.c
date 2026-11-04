#include "s3_tg_command_worker.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const s3_tg_command_owner_t owner={110001,110001};
static const char token[]="12345:MOCK_ONLY";
static const char chat[]="110001";
static s3_tg_buffers_t buf;
static s3_tg_command_batch_t batch;
static s3_tg_command_view_t view;

typedef struct {
    unsigned sent,commit_calls,pauses;
    uint64_t persisted;
    bool fail_post;
    bool bad_ack;
    bool fail_commit;
    bool pause_ok;
} fake_t;
static fake_t fake;
static bool post(void *ctx,const char *tok,const char *req,size_t n,
                 char *resp,size_t capacity,size_t *written)
{
    fake_t *f=ctx;
    assert(strcmp(tok,token)==0);
    assert(n>0 && n<3200 && strstr(req,"\"chat_id\":110001")!=NULL);
    assert(strstr(req,"\"text\":")!=NULL);
    assert(strstr(req,"password")==NULL);
    ++f->sent;
    if(f->fail_post) return false;
    const char *valid=f->bad_ack
        ? "{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":999}}}"
        : "{\"ok\":true,\"result\":{\"message_id\":24,\"chat\":{\"id\":110001}}}";
    const size_t len=strlen(valid);
    assert(len<capacity);
    memcpy(resp,valid,len);
    *written=len;
    return true;
}
static bool commit(void *ctx,uint64_t update_id)
{
    fake_t *f=ctx;
    ++f->commit_calls;
    if(f->fail_commit) return false;
    assert(update_id>f->persisted);
    f->persisted=update_id;
    return true;
}
static bool pause(void *ctx)
{
    fake_t *f=ctx;
    ++f->pauses;
    return f->pause_ok;
}
static void reset(void)
{
    memset(&fake,0,sizeof(fake));
    memset(&view,0,sizeof(view));
    memset(&batch,0,sizeof(batch));
    memset(&buf,0,sizeof(buf));
    fake.persisted=10;
    view.monitor=S3_TG_MON_DEGRADED;
    batch.count=1;
    batch.updates[0].update_id=11;
    batch.updates[0].kind=S3_TG_CMD_STATUS;
}
static bool run(uint64_t *cursor,s3_tg_cmd_durable_pause_fn p)
{
    return s3_tg_cmd_process_batch(&batch,&view,owner,token,chat,
                                  post,&fake,p,&fake,
                                  commit,&fake,&buf,cursor);
}
static void success(void)
{
    reset();
    uint64_t cursor=10;
    assert(run(&cursor,pause));
    assert(cursor==11 && fake.persisted==11 &&
           fake.sent==1 && fake.commit_calls==1);
    assert(!run(&cursor,pause)); /* replay is not accepted */
    assert(fake.sent==1);
    puts("TGCM_WORKER_VERIFIED_REPLY_DURABLE_CURSOR_PASS");
}
static void ignored(void)
{
    reset();
    batch.updates[0].kind=S3_TG_CMD_IGNORE;
    uint64_t cursor=10;
    assert(run(&cursor,pause) && cursor==11);
    assert(fake.sent==0 && fake.commit_calls==1);
    puts("TGCM_WORKER_IGNORE_WITHOUT_REPLY_PASS");
}
static void pause_guard(void)
{
    reset();
    batch.updates[0].kind=S3_TG_CMD_PAUSE_REQUEST;
    uint64_t cursor=10;
    assert(!run(&cursor,NULL));
    assert(fake.pauses==0 && fake.sent==0 && cursor==10);
    assert(!run(&cursor,pause));
    assert(fake.pauses==1 && fake.sent==0 && cursor==10);
    fake.pause_ok=true;
    assert(run(&cursor,pause));
    assert(fake.pauses==2 && fake.sent==1 && cursor==11);
    puts("TGCM_WORKER_PAUSE_DURABLE_GUARD_PASS");
}
static void failure_matrix(void)
{
    reset();
    uint64_t cursor=10;
    fake.fail_post=true;
    assert(!run(&cursor,pause));
    assert(cursor==10 && fake.commit_calls==0 && fake.sent==1);
    fake.fail_post=false;fake.bad_ack=true;
    assert(!run(&cursor,pause));
    assert(cursor==10 && fake.commit_calls==0 && fake.sent==2);
    fake.bad_ack=false;fake.fail_commit=true;
    assert(!run(&cursor,pause));
    assert(cursor==10 && fake.commit_calls==1 && fake.sent==3);
    fake.fail_commit=false;
    assert(run(&cursor,pause));
    assert(cursor==11 && fake.persisted==11 && fake.sent==4);
    puts("TGCM_WORKER_ACK_AND_COMMIT_FAILURE_NO_ADVANCE_PASS");
}
static void mixed_batch(void)
{
    reset();
    batch.count=3;
    batch.updates[1]=(s3_tg_command_item_t){12,S3_TG_CMD_IGNORE};
    batch.updates[2]=(s3_tg_command_item_t){15,S3_TG_CMD_USERS};
    uint64_t cursor=10;
    assert(run(&cursor,pause));
    assert(cursor==15 && fake.persisted==15 &&
           fake.sent==2 && fake.commit_calls==3);
    puts("TGCM_WORKER_ORDERED_BATCH_PASS");
}
static void preflight(void)
{
    reset();
    uint64_t cursor=10;
    s3_tg_command_owner_t wrong_owner={110001,999};
    assert(!s3_tg_cmd_process_batch(&batch,&view,wrong_owner,token,chat,
           post,&fake,pause,&fake,commit,&fake,&buf,&cursor));
    assert(fake.sent==0 && fake.commit_calls==0);
    assert(!s3_tg_cmd_process_batch(&batch,&view,owner,"bad/token",chat,
           post,&fake,pause,&fake,commit,&fake,&buf,&cursor));
    assert(fake.sent==0 && fake.commit_calls==0);
    assert(!s3_tg_cmd_process_batch(&batch,&view,owner,token,chat,
           post,&fake,pause,&fake,commit,&fake,&buf,NULL));
    assert(fake.sent==0 && fake.commit_calls==0);
    puts("TGCM_WORKER_INVALID_PROVISIONING_NO_NETWORK_PASS");
}
int main(void)
{
    success();ignored();pause_guard();failure_matrix();mixed_batch();preflight();
    puts("S3_TGCM1_WORKER_INJECTED_END_TO_END_PASS");
}
