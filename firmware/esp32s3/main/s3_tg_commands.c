#include "s3_tg_commands.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"

#define TG_MAX_EXACT_INTEGER UINT64_C(9007199254740991)
#define TG_MAX_USER_ID INT64_C(4503599627370495)

static unsigned count_key(const cJSON *obj, const char *key)
{
    if (!cJSON_IsObject(obj)) return 0U;
    unsigned count=0U;
    for (const cJSON *p=obj->child;p;p=p->next)
        if (p->string && strcmp(p->string,key)==0) ++count;
    return count;
}

static bool complete_json(const char *s,size_t len)
{
    if (!s || len==0U || len>S3_TG_CMD_MAX_JSON) return false;
    bool quoted=false,escaped=false;
    for (size_t i=0;i<len;++i) {
        const unsigned char c=(unsigned char)s[i];
        if (c==0U) return false;
        if (i+5U<len && s[i]=='\\' &&
            (s[i+1U]=='u'||s[i+1U]=='U') &&
            s[i+2U]=='0' && s[i+3U]=='0' &&
            s[i+4U]=='0' && s[i+5U]=='0') return false;

        /* cJSON may accept unescaped control bytes inside a JSON string.
         * Reject them here before allocating and interpreting any tree. */
        if (quoted) {
            if (c<0x20U) return false; /* even after backslash */
            if (escaped) escaped=false;
            else if (c=='\\') escaped=true;
            else if (c=='"') quoted=false;
        } else if (c=='"') quoted=true;
    }
    return !quoted && !escaped;
}

static bool number_exact(const cJSON *node,int64_t lo,int64_t hi,
                         int64_t *out)
{
    if (!cJSON_IsNumber(node) || !out) return false;
    const double d=node->valuedouble;
    if (!isfinite(d) || d<(double)lo || d>(double)hi ||
        floor(d)!=d) return false;
    *out=(int64_t)d;
    return true;
}

static bool uint_exact(const cJSON *node,uint64_t *out)
{
    if (!cJSON_IsNumber(node) || !out) return false;
    const double d=node->valuedouble;
    if (!isfinite(d) || d<1.0 || d>(double)TG_MAX_EXACT_INTEGER ||
        floor(d)!=d) return false;
    *out=(uint64_t)d;
    return true;
}

static s3_tg_command_kind_t classify(const char *s)
{
    if (!s || s[0]!='/') return S3_TG_CMD_IGNORE;
    /* Reject mentions (@OtherBot), whitespace/parameters and Unicode.
     * Commands are exact, case-sensitive ASCII bytes. */
    const size_t n=strnlen(s,129U);
    if (n<2U || n>128U) return S3_TG_CMD_IGNORE;
    for (size_t i=1U;i<n;++i) {
        const char c=s[i];
        if (!((c>='a' && c<='z') || c=='_'))
            return S3_TG_CMD_IGNORE;
    }
    if (!strcmp(s,"/start")) return S3_TG_CMD_START;
    if (!strcmp(s,"/help")) return S3_TG_CMD_HELP;
    if (!strcmp(s,"/status")) return S3_TG_CMD_STATUS;
    if (!strcmp(s,"/users")) return S3_TG_CMD_USERS;
    if (!strcmp(s,"/alerts")) return S3_TG_CMD_ALERTS;
    if (!strcmp(s,"/mode")) return S3_TG_CMD_MODE;
    if (!strcmp(s,"/pause")) return S3_TG_CMD_PAUSE_REQUEST;
    return S3_TG_CMD_UNKNOWN; /* unsupported slash commands are inert */
}

/* Ambiguous critical fields invalidate the entire batch; no partial ACK. */
static bool parse_item(const cJSON *obj,s3_tg_command_owner_t owner,
                       s3_tg_command_item_t *out)
{
    if (!cJSON_IsObject(obj) || count_key(obj,"update_id")!=1U ||
        count_key(obj,"message")>1U) return false;
    const cJSON *id=cJSON_GetObjectItemCaseSensitive(obj,"update_id");
    if (!uint_exact(id,&out->update_id)) return false;
    out->kind=S3_TG_CMD_IGNORE;
    const cJSON *message=cJSON_GetObjectItemCaseSensitive(obj,"message");
    if (!message) return true; /* edited_message / callbacks are inert */
    if (!cJSON_IsObject(message) || count_key(message,"chat")>1U ||
        count_key(message,"from")>1U ||
        count_key(message,"text")>1U) return false;

    const cJSON *chat=cJSON_GetObjectItemCaseSensitive(message,"chat");
    const cJSON *from=cJSON_GetObjectItemCaseSensitive(message,"from");
    const cJSON *text=cJSON_GetObjectItemCaseSensitive(message,"text");
    if (!chat || !from || !text) return true; /* photo/media/no sender ignored */
    if (!cJSON_IsObject(chat) || !cJSON_IsObject(from) ||
        count_key(chat,"id")!=1U || count_key(chat,"type")!=1U ||
        count_key(from,"id")!=1U || count_key(from,"is_bot")!=1U)
        return false;

    const cJSON *cid=cJSON_GetObjectItemCaseSensitive(chat,"id");
    const cJSON *uid=cJSON_GetObjectItemCaseSensitive(from,"id");
    const cJSON *type=cJSON_GetObjectItemCaseSensitive(chat,"type");
    const cJSON *bot=cJSON_GetObjectItemCaseSensitive(from,"is_bot");
    int64_t chat_id=0, user_id=0;
    if (!number_exact(cid,1,TG_MAX_USER_ID,&chat_id) ||
        !number_exact(uid,1,TG_MAX_USER_ID,&user_id) ||
        !cJSON_IsString(type) || !type->valuestring ||
        !cJSON_IsBool(bot)) return false;

    if (chat_id!=owner.owner_private_chat_id ||
        user_id!=owner.owner_user_id ||
        strcmp(type->valuestring,"private")!=0 ||
        !cJSON_IsFalse(bot)) return true; /* unauthorized: no reply */

    if (!cJSON_IsString(text) || !text->valuestring) return true;
    out->kind=classify(text->valuestring);
    return true;
}

bool s3_tg_commands_decode(const char *json,size_t len,
                           s3_tg_command_owner_t owner,
                           uint64_t last_durable_update_id,
                           s3_tg_command_batch_t *out)
{
    if (!out) return false;
    memset(out,0,sizeof(*out));
    if (!complete_json(json,len) ||
        owner.owner_user_id<=0 || owner.owner_user_id>TG_MAX_USER_ID ||
        owner.owner_private_chat_id<=0 ||
        owner.owner_private_chat_id>TG_MAX_USER_ID ||
        last_durable_update_id>TG_MAX_EXACT_INTEGER) return false;

    const char *end=NULL;
    cJSON *root=cJSON_ParseWithLengthOpts(json,len,&end,false);
    if (!root) return false;
    bool ok=false;
    s3_tg_command_batch_t staging={0};
    do {
        if (!end || end>json+len) break;
        bool trailing=false;
        for (const char *p=end;p<json+len;++p)
            if (*p!=' ' && *p!='\n' && *p!='\r' && *p!='\t')
                trailing=true;
        if (trailing || !cJSON_IsObject(root) ||
            count_key(root,"ok")!=1U ||
            count_key(root,"result")!=1U) break;
        const cJSON *status=cJSON_GetObjectItemCaseSensitive(root,"ok");
        const cJSON *result=cJSON_GetObjectItemCaseSensitive(root,"result");
        if (!cJSON_IsTrue(status) || !cJSON_IsArray(result)) break;
        const int count=cJSON_GetArraySize(result);
        if (count<0 || count>(int)S3_TG_CMD_MAX_BATCH) break;

        uint64_t last_seen=0U;
        bool failed=false;
        for (int i=0;i<count;++i) {
            s3_tg_command_item_t item={0};
            if (!parse_item(cJSON_GetArrayItem(result,i),owner,&item) ||
                (i>0 && item.update_id<=last_seen)) {
                failed=true;
                break;
            }
            last_seen=item.update_id;
            if (item.update_id>last_durable_update_id)
                staging.updates[staging.count++]=item;
        }
        if (failed) break;
        *out=staging;
        ok=true;
    } while (0);
    cJSON_Delete(root);
    if (!ok) memset(out,0,sizeof(*out));
    return ok;
}

bool s3_tg_commands_next_offset(uint64_t confirmed_id,
                                uint64_t *next_offset)
{
    if (!next_offset) return false;
    *next_offset=0U;
    if (confirmed_id==0U || confirmed_id>=TG_MAX_EXACT_INTEGER)
        return false;
    *next_offset=confirmed_id+1U;
    return true;
}

bool s3_tg_commands_format_reply(s3_tg_command_kind_t kind,
                                 const s3_tg_command_view_t *view,
                                 char *out,size_t capacity)
{
    if (!out || !capacity) return false;
    out[0]='\0';
    if (!view || capacity>S3_TG_CMD_MAX_REPLY ||
        view->monitor>S3_TG_MON_RUNNING ||
        view->users_count>S3_TG_CMD_MAX_USER_COUNT ||
        view->pending_alerts>S3_TG_CMD_MAX_ALERT_COUNT) return false;

    const char *mode="Не включено: не пройдены проверки Dahua/устройства.";
    const char *health=view->monitor==S3_TG_MON_RUNNING?"RUNNING":
                       view->monitor==S3_TG_MON_DEGRADED?"DEGRADED":"UNCONFIGURED";
    int n=-1;
    switch(kind) {
    case S3_TG_CMD_START:
    case S3_TG_CMD_HELP:
        n=snprintf(out,capacity,
          "Dahua Guard\n/start /help - команды\n/status - состояние\n"
          "/users - список (число)\n/alerts - уведомления\n"
          "/mode - режим удаления\n/pause - запрос остановки");
        break;
    case S3_TG_CMD_STATUS:
        n=snprintf(out,capacity,
          "Dahua Guard\nМониторинг: %s\nСписок: %s\nУдаление: BLOCKED",
          health,view->users_validated_complete?"подтверждён":"не подтверждён");
        break;
    case S3_TG_CMD_USERS:
        if (view->users_validated_complete)
            n=snprintf(out,capacity,"Полный список: %u учётных записей (без имён).",
                       view->users_count);
        else n=snprintf(out,capacity,"Полнота списка пользователей не подтверждена.");
        break;
    case S3_TG_CMD_ALERTS:
        if (view->alerts_count_verified)
            n=snprintf(out,capacity,"Очередь уведомлений: %u.",view->pending_alerts);
        else n=snprintf(out,capacity,"Состояние очереди уведомлений не подтверждено.");
        break;
    case S3_TG_CMD_MODE:
        n=snprintf(out,capacity,"Автоудаление: BLOCKED. %s",mode);
        break;
    case S3_TG_CMD_UNKNOWN:
        n=snprintf(out,capacity,
          "Команда недоступна. Используй /help. Изменение аккаунтов через чат запрещено.");
        break;
    /* A real safety state change is external and must be durable before
     * any 'pause applied' reply, so do not issue a success response here. */
    case S3_TG_CMD_PAUSE_REQUEST:
    case S3_TG_CMD_IGNORE:
    default: return false;
    }
    if (n<0 || (size_t)n>=capacity) {
        out[0]='\0';
        return false;
    }
    return true;
}
