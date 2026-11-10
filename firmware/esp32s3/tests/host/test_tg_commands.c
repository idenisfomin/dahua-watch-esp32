#include "s3_tg_commands.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const s3_tg_command_owner_t owner={110001,110001};
static char json[10000];
static s3_tg_command_batch_t batch;

static bool decode(const char *s,uint64_t acknowledged)
{
    memset(&batch,0xa5,sizeof(batch));
    return s3_tg_commands_decode(s,strlen(s),owner,acknowledged,&batch);
}

static void make_one(uint64_t id,long user,long chat,const char *chat_type,
                     const char *bot,const char *text)
{
    const int n=snprintf(json,sizeof(json),
       "{\"ok\":true,\"result\":[{\"update_id\":%llu,"
       "\"message\":{\"chat\":{\"id\":%ld,\"type\":\"%s\"},"
       "\"from\":{\"id\":%ld,\"is_bot\":%s},\"text\":\"%s\"}}]}",
       (unsigned long long)id,chat,chat_type,user,bot,text);
    assert(n>0 && (size_t)n<sizeof(json));
}
static void expect_command(const char *command,s3_tg_command_kind_t expected)
{
    make_one(10,110001,110001,"private","false",command);
    assert(decode(json,0));
    assert(batch.count==1 && batch.updates[0].update_id==10);
    assert(batch.updates[0].kind==expected);
}

static void supported(void)
{
    expect_command("/start",S3_TG_CMD_START);
    expect_command("/help",S3_TG_CMD_HELP);
    expect_command("/status",S3_TG_CMD_STATUS);
    expect_command("/users",S3_TG_CMD_USERS);
    expect_command("/alerts",S3_TG_CMD_ALERTS);
    expect_command("/mode",S3_TG_CMD_MODE);
    expect_command("/pause",S3_TG_CMD_PAUSE_REQUEST);
    puts("TG01_KNOWN_OWNER_COMMANDS_PASS");
}
static void unauthorized(void)
{
    make_one(10,110002,110001,"private","false","/status");
    assert(decode(json,0) && batch.updates[0].kind==S3_TG_CMD_IGNORE);
    make_one(10,110001,110002,"private","false","/status");
    assert(decode(json,0) && batch.updates[0].kind==S3_TG_CMD_IGNORE);
    make_one(10,110001,110001,"group","false","/status");
    assert(decode(json,0) && batch.updates[0].kind==S3_TG_CMD_IGNORE);
    make_one(10,110001,110001,"supergroup","false","/status");
    assert(decode(json,0) && batch.updates[0].kind==S3_TG_CMD_IGNORE);
    make_one(10,110001,110001,"private","true","/status");
    assert(decode(json,0) && batch.updates[0].kind==S3_TG_CMD_IGNORE);
    const s3_tg_command_owner_t unconfigured={0,0};
    assert(!s3_tg_commands_decode(json,strlen(json),unconfigured,0,&batch));
    assert(batch.count==0);
    puts("TG02_STRICT_OWNER_PRIVATE_NONBOT_PASS");
}
static void forbidden(void)
{
    static const char *ignored[]={"/status@other_bot","/status now",
                                   "/Status","/delete admin",
                                   "hello","/","/users;", "/resume ",
                                   "/status@dahua_guard"};
    for(size_t i=0;i<sizeof(ignored)/sizeof(ignored[0]);++i)
        expect_command(ignored[i],S3_TG_CMD_IGNORE);
    static const char *unknown[]={"/delete","/arm","/resume",
                                  "/enable","/allow","/factory_reset"};
    for(size_t i=0;i<sizeof(unknown)/sizeof(unknown[0]);++i)
        expect_command(unknown[i],S3_TG_CMD_UNKNOWN);
    const char *edited="{\"ok\":true,\"result\":[{\"update_id\":7,"
                       "\"edited_message\":{\"text\":\"/pause\"}}]}";
    assert(decode(edited,0) && batch.count==1 &&
           batch.updates[0].kind==S3_TG_CMD_IGNORE);
    puts("TG03_UNSUPPORTED_AND_EDITS_INERT_PASS");
}
static void replay_and_batch(void)
{
    const char *ordered=
        "{\"ok\":true,\"result\":["
        "{\"update_id\":7},"
        "{\"update_id\":10,\"message\":{\"chat\":{\"id\":110001,\"type\":\"private\"},"
        "\"from\":{\"id\":110001,\"is_bot\":false},\"text\":\"/status\"}},"
        "{\"update_id\":13},"
        "{\"update_id\":18}]}";
    assert(decode(ordered,8));
    assert(batch.count==3 && batch.updates[0].update_id==10 &&
           batch.updates[0].kind==S3_TG_CMD_STATUS &&
           batch.updates[1].update_id==13 &&
           batch.updates[2].update_id==18);
    assert(decode(ordered,18) && batch.count==0);
    const char *bad_order="{\"ok\":true,\"result\":["
             "{\"update_id\":10},{\"update_id\":9}]}";
    assert(!decode(bad_order,0) && batch.count==0);
    const char *dupe="{\"ok\":true,\"result\":["
             "{\"update_id\":10},{\"update_id\":10}]}";
    assert(!decode(dupe,0) && batch.count==0);
    puts("TG04_TG07_ORDER_AND_REPLAY_PASS");
}
static void malformed(void)
{
    static const char *bad[]={
       "{",
       "{\"ok\":false,\"result\":[]}",
       "{\"ok\":true,\"result\":{}}",
       "{\"ok\":true,\"ok\":true,\"result\":[]}",
       "{\"ok\":true,\"result\":[{\"update_id\":1,\"update_id\":2}]}",
       "{\"ok\":true,\"result\":[{\"update_id\":1,"
        "\"message\":{\"text\":\"/pause\",\"text\":\"/status\"}}]}",
       "{\"ok\":true,\"result\":[{\"update_id\":0}]}",
       "{\"ok\":true,\"result\":[{\"update_id\":1.5}]}",
       "{\"ok\":true,\"result\":[{\"update_id\":9007199254740992}]}",
       "{\"ok\":true,\"result\":[{\"update_id\":1,"
        "\"message\":{\"text\":\"\\u0000\"}}]}",
       "{\"ok\":true,\"result\":[]} trailing",
       "{\"ok\":true,\"result\":[1]}",
       "{\"ok\":true,\"result\":[{\"update_id\":1},"
       "{\"update_id\":2},{\"update_id\":3},{\"update_id\":4},{\"update_id\":5}]}",
    };
    for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        assert(!decode(bad[i],0));
        assert(batch.count==0);
    }
    memset(json,'X',sizeof(json));
    assert(!s3_tg_commands_decode(json,sizeof(json),owner,0,&batch));
    assert(batch.count==0);
    const char raw_newline[]="{\"ok\":true,\"result\":[{\"update_id\":1,"
                              "\"message\":{\"text\":\"/pause\n\"}}]}";
    assert(!decode(raw_newline,0) && batch.count==0);
    /* CJSON must not accept backslash followed by a literal LF either. */
    char raw_backslash_newline[256];
    const char *pos=strstr(raw_newline,"/pause");
    assert(pos!=NULL);
    const size_t prefix=(size_t)(pos-raw_newline)+6U;
    assert(strlen(raw_newline)+2U<sizeof(raw_backslash_newline));
    memcpy(raw_backslash_newline,raw_newline,prefix);
    raw_backslash_newline[prefix]=0x5c;
    memcpy(raw_backslash_newline+prefix+1U,
           raw_newline+prefix,strlen(raw_newline+prefix)+1U);
    assert(!decode(raw_backslash_newline,0) && batch.count==0);
    const char raw_nul[]="{\"ok\":true,\0\"result\":[]}";
    assert(!s3_tg_commands_decode(raw_nul,sizeof(raw_nul)-1U,owner,0,&batch));
    assert(batch.count==0);
    puts("TG05_TG06_MALFORMED_DUPLICATE_OVERSIZE_FAIL_CLOSED_PASS");
}
static void render_and_offset(void)
{
    char buf[S3_TG_CMD_MAX_REPLY];
    const s3_tg_command_view_t v={
        .monitor=S3_TG_MON_DEGRADED,
        .users_validated_complete=false,
        .users_count=0,
        .alerts_count_verified=false,
        .pending_alerts=0
    };
    assert(s3_tg_commands_format_reply(S3_TG_CMD_USERS,&v,buf,sizeof(buf)));
    assert(strstr(buf,"не подтверждена")!=NULL);
    assert(s3_tg_commands_format_reply(S3_TG_CMD_STATUS,&v,buf,sizeof(buf)));
    assert(strstr(buf,"DEGRADED")!=NULL);
    assert(s3_tg_commands_format_reply(S3_TG_CMD_MODE,&v,buf,sizeof(buf)));
    assert(strstr(buf,"BLOCKED")!=NULL);
    assert(s3_tg_commands_format_reply(S3_TG_CMD_ALERTS,&v,buf,sizeof(buf)));
    assert(strstr(buf,"не подтверждено")!=NULL);
    assert(s3_tg_commands_format_reply(S3_TG_CMD_HELP,&v,buf,sizeof(buf)));
    assert(strstr(buf,"/pause")!=NULL);
    assert(!s3_tg_commands_format_reply(S3_TG_CMD_PAUSE_REQUEST,&v,
                                         buf,sizeof(buf)));
    assert(buf[0]=='\0');
    assert(!s3_tg_commands_format_reply(S3_TG_CMD_IGNORE,&v,buf,sizeof(buf)));
    assert(buf[0]=='\0');

    const s3_tg_command_view_t good={
        .monitor=S3_TG_MON_RUNNING,.users_validated_complete=true,
        .users_count=5,.alerts_count_verified=true,.pending_alerts=2
    };
    assert(s3_tg_commands_format_reply(S3_TG_CMD_USERS,&good,buf,sizeof(buf)));
    assert(strstr(buf,"5")!=NULL);
    assert(s3_tg_commands_format_reply(S3_TG_CMD_ALERTS,&good,buf,sizeof(buf)));
    assert(strstr(buf,"2")!=NULL);
    assert(!s3_tg_commands_format_reply(S3_TG_CMD_STATUS,&good,buf,8));
    assert(buf[0]=='\0');
    uint64_t next=0;
    assert(!s3_tg_commands_next_offset(0,&next) && next==0);
    assert(s3_tg_commands_next_offset(7,&next) && next==8);
    assert(!s3_tg_commands_next_offset(UINT64_MAX,&next) && next==0);
    puts("TG08_TG09_RENDER_PAUSE_AND_OFFSET_PASS");
}
int main(void)
{
    supported();
    unauthorized();
    forbidden();
    replay_and_batch();
    malformed();
    render_and_offset();
    puts("S3_TGCM1_COMMAND_PARSER_ORACLE_PASS");
    return 0;
}
