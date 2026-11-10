#include "dahua_snapshot.h"
#include <stdbool.h>
#include <string.h>
#include "cJSON.h"

static bool safe_name(const char *s)
{
    if (!s || !s[0]) return false;
    for (size_t i = 0; i < DAHUA_MAX_NAME; ++i) {
        const unsigned char c=(unsigned char)s[i];
        if (c == 0) return true;
        if (!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
              (c>='0' && c<='9') || c=='_' || c=='-' || c=='.')) return false;
    }
    return false;
}
static unsigned int count_key(const cJSON *obj,const char *key)
{
    unsigned int result=0;
    if (!cJSON_IsObject(obj)) return 0;
    for (const cJSON *p=obj->child;p;p=p->next)
        if (p->string && strcmp(p->string,key)==0) ++result;
    return result;
}
static bool same_folded(const char *a,const char *b)
{
    while (*a && *b) {
        char x=*a++,y=*b++;
        if (x>='A' && x<='Z') x=(char)(x+32);
        if (y>='A' && y<='Z') y=(char)(y+32);
        if (x!=y) return false;
    }
    return *a==0 && *b==0;
}
bool dahua_json_depth_ok(const char *json,size_t len,unsigned max_depth)
{
    if (!json) return false;
    unsigned depth=0;
    bool in_string=false,escaped=false;
    for (size_t i=0;i<len;++i) {
        const char c=json[i];
        if (in_string) {
            if (escaped) escaped=false;
            else if (c=='\\') escaped=true;
            else if (c=='"') in_string=false;
            continue;
        }
        if (c=='"') in_string=true;
        else if (c=='[' || c=='{') {
            if (++depth>max_depth) return false;
        } else if ((c==']' || c=='}') && depth>0) --depth;
    }
    return true;
}
/*
 * cJSON owns copies of every string value, including fields this parser
 * ignores (a firmware may return password hashes or memos). Wipe them
 * before cJSON_Delete so freed heap blocks do not retain account data.
 * Iterative over siblings; recursion depth is bounded by the pre-check.
 */
static void wipe_tree(cJSON *node)
{
    for (cJSON *p=node;p;p=p->next) {
        if (p->child) wipe_tree(p->child);
        if (p->valuestring) {
            volatile char *v=p->valuestring;
            for (size_t i=0;v[i];++i) v[i]=0;
        }
    }
}
const char *snapshot_result_name(snapshot_result_t r)
{
    switch (r) {
    case SNAP_FORMAT_VALID_UNVERIFIED:return "format_valid_completeness_unverified";
    case SNAP_TOO_LARGE:return "too_large";
    case SNAP_MALFORMED:return "malformed";
    case SNAP_REJECTED:return "rpc_rejected";
    case SNAP_INVALID:return "invalid_fields";
    case SNAP_DUPLICATE:return "duplicate_name";
    case SNAP_TOO_MANY:return "too_many";
    default:return "unknown";
    }
}
snapshot_result_t dahua_snapshot_parse(const char *json,size_t len,
                                       int expected_rpc_id,users_snapshot_t *out)
{
    if (!out) return SNAP_INVALID;
    memset(out,0,sizeof(*out));
    if (!json || !len) return SNAP_MALFORMED;
    if (len>DAHUA_MAX_RPC_BYTES) return SNAP_TOO_LARGE;
    /*
     * cJSON valuestring is NUL-terminated: an escaped NUL inside a name
     * could be interpreted as a shorter, trusted account name.
     * Reject escaped NUL anywhere in this bounded response.
     */
    for (size_t i=0;i<len;++i) {
        if (json[i]=='\0') return SNAP_MALFORMED;
        if (i+5<len && json[i]=='\\' &&
            (json[i+1]=='u' || json[i+1]=='U') &&
            json[i+2]=='0' && json[i+3]=='0' &&
            json[i+4]=='0' && json[i+5]=='0')
            return SNAP_MALFORMED;
    }
    if (!dahua_json_depth_ok(json,len,DAHUA_MAX_JSON_DEPTH)) return SNAP_MALFORMED;
    const char *end=NULL;
    cJSON *root=cJSON_ParseWithLengthOpts(json,len,&end,false);
    if (!root) return SNAP_MALFORMED;
    snapshot_result_t status=SNAP_INVALID;
    if (!end || end>json+len) goto cleanup;
    for (const char *p=end;p<json+len;++p)
        if (*p!=' ' && *p!='\t' && *p!='\n' && *p!='\r') {
            status=SNAP_MALFORMED;goto cleanup;
        }
    if (!cJSON_IsObject(root)) goto cleanup;
    if (count_key(root,"id")!=1 || count_key(root,"result")!=1 ||
        count_key(root,"params")>1) goto cleanup;
    const cJSON *id=cJSON_GetObjectItemCaseSensitive(root,"id");
    const cJSON *result=cJSON_GetObjectItemCaseSensitive(root,"result");
    if (!cJSON_IsNumber(id) || id->valuedouble!=(double)expected_rpc_id ||
        !cJSON_IsBool(result)) goto cleanup;
    if (!cJSON_IsTrue(result)) { status=SNAP_REJECTED;goto cleanup; }
    if (count_key(root,"params")!=1) goto cleanup;
    const cJSON *params=cJSON_GetObjectItemCaseSensitive(root,"params");
    if (count_key(params,"users")!=1) goto cleanup;
    const cJSON *users=cJSON_GetObjectItemCaseSensitive(params,"users");
    if (!cJSON_IsArray(users)) goto cleanup;
    const int count=cJSON_GetArraySize(users);
    if (count<1) goto cleanup;
    if (count>(int)DAHUA_MAX_USERS) { status=SNAP_TOO_MANY;goto cleanup; }
    for (int i=0;i<count;++i) {
        const cJSON *entry=cJSON_GetArrayItem(users,i);
        if (!cJSON_IsObject(entry)) goto cleanup;
        if (count_key(entry,"Name")!=1 || count_key(entry,"Group")>1)
            goto cleanup;
        const cJSON *name=cJSON_GetObjectItemCaseSensitive(entry,"Name");
        const cJSON *group=cJSON_GetObjectItemCaseSensitive(entry,"Group");
        if (!cJSON_IsString(name) || !safe_name(name->valuestring)) goto cleanup;
        const size_t n=strlen(name->valuestring);
        for (int j=0;j<i;++j)
            if (same_folded(out->users[j].name,name->valuestring)) {
                status=SNAP_DUPLICATE;goto cleanup;
            }
        memcpy(out->users[i].name,name->valuestring,n+1);
        if (group) {
            if (!cJSON_IsString(group) || !group->valuestring) goto cleanup;
            const size_t m=strlen(group->valuestring);
            if (!m || m>=sizeof(out->users[i].group)) goto cleanup;
            for (size_t k=0;k<m;++k) {
                unsigned char ch=(unsigned char)group->valuestring[k];
                if (ch<0x20 || ch==0x7f) goto cleanup;
            }
            memcpy(out->users[i].group,group->valuestring,m+1);
        }
    }
    out->count=(size_t)count;
    out->validated_complete=0;
    status=SNAP_FORMAT_VALID_UNVERIFIED;
cleanup:
    if (status!=SNAP_FORMAT_VALID_UNVERIFIED) memset(out,0,sizeof(*out));
    wipe_tree(root);
    cJSON_Delete(root);
    return status;
}
