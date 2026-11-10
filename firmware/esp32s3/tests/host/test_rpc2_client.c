#include "dahua_rpc2_client.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"

enum {
 GOOD, STRING_SESSION, NEW_SESSION, BAD_CHALLENGE, WRONG_CHALLENGE_ID,
 DUP_CHALLENGE, BAD_SESSION, FAIL_CHALLENGE_TRANSPORT, FAIL_AUTH_TRANSPORT,
 AUTH_DENIED, AUTH_WRONG_ID, AUTH_BAD_SESSION, FAIL_LIST_TRANSPORT,
 BAD_LIST, BAD_LIST_ID, BAD_LIST_DUPLICATES, OVERSIZED_LIST,
 FAIL_LOGOUT_TRANSPORT, LOGOUT_DENIED
};
typedef struct {int scenario,calls,logouts,lists;} mock_t;
static bool mock_send(void *context,bool login_endpoint,const char *req,
                      size_t req_len,char *resp,size_t cap,size_t *resp_len)
{
    mock_t *m=context;
    ++m->calls;
    assert(req_len==strlen(req)&&req_len<1024U);
    assert(strstr(req,"fixture-only-password")==NULL);
    cJSON *j=cJSON_ParseWithLengthOpts(req,req_len,NULL,false);
    assert(cJSON_IsObject(j));
    const cJSON *method=cJSON_GetObjectItemCaseSensitive(j,"method");
    const cJSON *id=cJSON_GetObjectItemCaseSensitive(j,"id");
    const cJSON *ses=cJSON_GetObjectItemCaseSensitive(j,"session");
    const cJSON *params=cJSON_GetObjectItemCaseSensitive(j,"params");
    assert(cJSON_IsString(method)&&cJSON_IsNumber(id)&&cJSON_IsObject(params));
    int step=id->valueint;
    char body[512]="";
    if (!strcmp(method->valuestring,"global.login")) {
        assert(login_endpoint);
        const cJSON *pass=cJSON_GetObjectItemCaseSensitive(params,"password");
        const cJSON *user=cJSON_GetObjectItemCaseSensitive(params,"userName");
        assert(cJSON_IsString(user)&&!strcmp(user->valuestring,"lab_account"));
        assert(cJSON_IsString(pass));
        if (step==1) {
            assert(!ses && !strcmp(pass->valuestring,""));
            if (m->scenario==FAIL_CHALLENGE_TRANSPORT) {cJSON_Delete(j);return false;}
            if (m->scenario==BAD_CHALLENGE)
                strcpy(body,"{\"id\":1,\"result\":false,\"error\":{\"code\":1}}");
            else if (m->scenario==WRONG_CHALLENGE_ID)
                strcpy(body,"{\"id\":8,\"result\":false}");
            else if (m->scenario==DUP_CHALLENGE)
                strcpy(body,"{\"id\":1,\"id\":1,\"result\":false,\"error\":{\"code\":268632079},\"params\":{\"encryption\":\"Default\",\"realm\":\"Test Realm 001\",\"random\":\"123456789\"},\"session\":123}");
            else if (m->scenario==BAD_SESSION)
                strcpy(body,"{\"id\":1,\"result\":false,\"error\":{\"code\":268632079},\"params\":{\"encryption\":\"Default\",\"realm\":\"Test Realm 001\",\"random\":\"123456789\"},\"session\":\"../bad\"}");
            else if (m->scenario==STRING_SESSION)
                strcpy(body,"{\"id\":1,\"result\":false,\"error\":{\"code\":268632079},\"params\":{\"encryption\":\"Default\",\"realm\":\"Test Realm 001\",\"random\":\"123456789\"},\"session\":\"abc-123\"}");
            else
                strcpy(body,"{\"id\":1,\"result\":false,\"error\":{\"code\":268632079},\"params\":{\"encryption\":\"Default\",\"realm\":\"Test Realm 001\",\"random\":\"123456789\"},\"session\":123}");
        } else {
            assert(step==2&&ses);
            assert(!strcmp(pass->valuestring,"83A1640489FCAF5F9A9AF91B75CF4ED8"));
            if (m->scenario==STRING_SESSION)
                assert(cJSON_IsString(ses)&&!strcmp(ses->valuestring,"abc-123"));
            else assert(cJSON_IsNumber(ses)&&ses->valuedouble==123.0);
            if (m->scenario==FAIL_AUTH_TRANSPORT) {cJSON_Delete(j);return false;}
            if (m->scenario==AUTH_DENIED) strcpy(body,"{\"id\":2,\"result\":false}");
            else if (m->scenario==AUTH_WRONG_ID) strcpy(body,"{\"id\":7,\"result\":true}");
            else if (m->scenario==AUTH_BAD_SESSION) strcpy(body,"{\"id\":2,\"result\":true,\"session\":\"bad/slash\"}");
            else if (m->scenario==NEW_SESSION) strcpy(body,"{\"id\":2,\"result\":true,\"session\":456}");
            else strcpy(body,"{\"id\":2,\"result\":true}");
        }
    } else if (!strcmp(method->valuestring,"userManager.getUserInfoAll")) {
        ++m->lists;
        assert(!login_endpoint&&step==3&&ses);
        if (m->scenario==NEW_SESSION) assert(cJSON_IsNumber(ses)&&ses->valuedouble==456.0);
        if (m->scenario==STRING_SESSION) assert(cJSON_IsString(ses)&&!strcmp(ses->valuestring,"abc-123"));
        if (m->scenario==FAIL_LIST_TRANSPORT) {cJSON_Delete(j);return false;}
        if (m->scenario==BAD_LIST)
            strcpy(body,"{\"id\":3,\"result\":true,\"params\":{\"users\":[]}}");
        else if (m->scenario==BAD_LIST_ID)
            strcpy(body,"{\"id\":9,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"}]}}");
        else if (m->scenario==BAD_LIST_DUPLICATES)
            strcpy(body,"{\"id\":3,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"},{\"Name\":\"ADMIN\"}]}}");
        else strcpy(body,"{\"id\":3,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\",\"Group\":\"admin\"},{\"Name\":\"guest-1\"}]}}");
        if (m->scenario==OVERSIZED_LIST) {cJSON_Delete(j);*resp_len=cap+1U;return true;}
    } else if (!strcmp(method->valuestring,"global.logout")) {
        ++m->logouts;
        assert(!login_endpoint&&step==4&&ses);
        if (m->scenario==FAIL_LOGOUT_TRANSPORT) {cJSON_Delete(j);return false;}
        if (m->scenario==LOGOUT_DENIED) strcpy(body,"{\"id\":4,\"result\":false}");
        else strcpy(body,"{\"id\":4,\"result\":true}");
    } else assert(!"unexpected RPC command");
    cJSON_Delete(j);
    size_t n=strlen(body);
    assert(n<cap);memcpy(resp,body,n);*resp_len=n;
    return true;
}
static void run(int scenario,dahua_rpc2_result_t expected,int calls,int logout,int lists)
{
    mock_t m={.scenario=scenario};
    users_snapshot_t *out=calloc(1,sizeof(*out));assert(out);
    dahua_rpc2_result_t r=dahua_rpc2_read_users_once(mock_send,&m,
        "lab_account","fixture-only-password",out);
    if(r!=expected)fprintf(stderr,"CASE %d expected %s got %s\n",
        scenario,dahua_rpc2_result_name(expected),dahua_rpc2_result_name(r));
    assert(r==expected&&m.calls==calls&&m.logouts==logout&&m.lists==lists);
    assert(out->validated_complete==0);
    if(r==DAHUA_RPC2_UNVERIFIED)assert(out->count==2);
    else assert(out->count==0&&out->users[0].name[0]=='\0');
    free(out);
}
int main(void)
{
    mock_t invalid_mock={0};
    users_snapshot_t *invalid_out=calloc(1,sizeof(*invalid_out));
    assert(invalid_out);
    assert(dahua_rpc2_read_users_once(mock_send,&invalid_mock,
        "../inject","fixture-only-password",invalid_out)==DAHUA_RPC2_INVALID_ARGUMENT);
    assert(dahua_rpc2_read_users_once(mock_send,&invalid_mock,
        "lab_account","",invalid_out)==DAHUA_RPC2_INVALID_ARGUMENT);
    assert(dahua_rpc2_read_users_once(NULL,NULL,
        "lab_account","fixture-only-password",invalid_out)==DAHUA_RPC2_INVALID_ARGUMENT);
    assert(invalid_mock.calls==0 && invalid_out->count==0);
    free(invalid_out);
    puts("RPC2_INVALID_ARGUMENTS_FAIL_CLOSED_PASS");
    run(GOOD,DAHUA_RPC2_UNVERIFIED,4,1,1);
    run(STRING_SESSION,DAHUA_RPC2_UNVERIFIED,4,1,1);
    run(NEW_SESSION,DAHUA_RPC2_UNVERIFIED,4,1,1);
    puts("RPC2_HAPPY_CASES_PASS");
    run(BAD_CHALLENGE,DAHUA_RPC2_CHALLENGE_INVALID,1,0,0);
    run(WRONG_CHALLENGE_ID,DAHUA_RPC2_CHALLENGE_INVALID,1,0,0);
    run(DUP_CHALLENGE,DAHUA_RPC2_CHALLENGE_INVALID,1,0,0);
    run(BAD_SESSION,DAHUA_RPC2_CHALLENGE_INVALID,1,0,0);
    run(FAIL_CHALLENGE_TRANSPORT,DAHUA_RPC2_TRANSPORT_ERROR,1,0,0);
    puts("RPC2_CHALLENGE_NEGATIVE_PASS");
    run(FAIL_AUTH_TRANSPORT,DAHUA_RPC2_TRANSPORT_ERROR,3,1,0);
    run(AUTH_DENIED,DAHUA_RPC2_AUTH_REJECTED,3,1,0);
    run(AUTH_WRONG_ID,DAHUA_RPC2_AUTH_REJECTED,3,1,0);
    run(AUTH_BAD_SESSION,DAHUA_RPC2_AUTH_REJECTED,3,1,0);
    puts("RPC2_AUTH_FAILURE_LOGOUT_PASS");
    run(FAIL_LIST_TRANSPORT,DAHUA_RPC2_TRANSPORT_ERROR,4,1,1);
    run(BAD_LIST,DAHUA_RPC2_LIST_INVALID,4,1,1);
    run(BAD_LIST_ID,DAHUA_RPC2_LIST_INVALID,4,1,1);
    run(BAD_LIST_DUPLICATES,DAHUA_RPC2_LIST_INVALID,4,1,1);
    run(OVERSIZED_LIST,DAHUA_RPC2_TRANSPORT_ERROR,4,1,1);
    puts("RPC2_LIST_FAILURE_FAIL_CLOSED_PASS");
    run(FAIL_LOGOUT_TRANSPORT,DAHUA_RPC2_LOGOUT_FAILED,4,1,1);
    run(LOGOUT_DENIED,DAHUA_RPC2_LOGOUT_FAILED,4,1,1);
    puts("RPC2_LOGOUT_FAILURE_PASS");
    puts("RPC2_HOST_ALL_CASES_PASS");
}
