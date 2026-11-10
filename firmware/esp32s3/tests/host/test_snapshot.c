#include "dahua_snapshot.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void check(const char *s,int id,snapshot_result_t wanted)
{
    users_snapshot_t *out=calloc(1,sizeof(*out));assert(out);
    snapshot_result_t got=dahua_snapshot_parse(s,strlen(s),id,out);
    if (got!=wanted) fprintf(stderr,"wanted %s got %s\n",
                           snapshot_result_name(wanted),snapshot_result_name(got));
    assert(got==wanted);
    assert(out->validated_complete==0);
    if (got!=SNAP_FORMAT_VALID_UNVERIFIED) assert(out->count==0 && out->users[0].name[0]==0);
    free(out);
}
int main(void)
{
    const char *good="{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\",\"Group\":\"admin\"},{\"Name\":\"operator-1\"}]}}";
    check(good,42,SNAP_FORMAT_VALID_UNVERIFIED);
    check(good,41,SNAP_INVALID);
    check("{\"id\":42,\"result\":false}",42,SNAP_REJECTED);
    check("{\"id\":42,\"result\":true}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"../admin\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"},{\"Name\":\"ADMIN\"}]}}",42,SNAP_DUPLICATE);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\",\"Group\":123}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"}]}}JUNK",42,SNAP_MALFORMED);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":",42,SNAP_MALFORMED);
    check("{\"id\":42,\"result\":1,\"params\":{\"users\":[{\"Name\":\"admin\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42.5,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\",\"Name\":\"guest\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\"}]},\"params\":{\"users\":[{\"Name\":\"guest\"}]}}",42,SNAP_INVALID);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\\u0000guest\"}]}}",42,SNAP_MALFORMED);
    check("{\"id\":42,\"result\":true,\"params\":{\"users\":[{\"Name\":\"admin\",\"Group\":\"a\",\"Group\":\"b\"}]}}",42,SNAP_INVALID);
    char huge[DAHUA_MAX_RPC_BYTES+1];
    memset(huge,'x',sizeof(huge));
    users_snapshot_t *out=calloc(1,sizeof(*out));assert(out);
    assert(dahua_snapshot_parse(huge,sizeof(huge),42,out)==SNAP_TOO_LARGE);
    free(out);
    puts("SNAPSHOT_HOST_TESTS_PASS");
}
