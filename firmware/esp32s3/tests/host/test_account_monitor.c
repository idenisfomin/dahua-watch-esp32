#include "s3_account_monitor.h"

#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static s3_account_monitor_t monitor; /* large: NEVER stack-allocate */
static s3_account_monitor_t mass;

static users_snapshot_t example(void)
{
    users_snapshot_t s = {0};
    s.validated_complete = 1; /* MOCK ORACLE ONLY. Real parser always says 0. */
    s.count = 2;
    strcpy(s.users[0].name, "admin");
    strcpy(s.users[0].group, "admin");
    strcpy(s.users[1].name, "operator");
    strcpy(s.users[1].group, "user");
    return s;
}
static void add(users_snapshot_t *s, const char *name, const char *group)
{
    assert(s->count < DAHUA_MAX_USERS);
    snapshot_user_t *u = &s->users[s->count++];
    strncpy(u->name,name,sizeof(u->name)-1);
    strncpy(u->group,group,sizeof(u->group)-1);
}
static void must_peek(s3_account_monitor_t *m, s3_alert_kind_t kind,
                      const char *name, s3_account_alert_t *e)
{
    assert(s3_account_monitor_peek(m,e));
    assert(e->token!=0);
    assert(e->kind==kind);
    assert(strcmp(e->name,name)==0);
}

static void reject_invalid_snapshots(void)
{
    users_snapshot_t s = example();
    s.validated_complete = 0;
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    s.count=0;
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    s.count=DAHUA_MAX_USERS+1;
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    strcpy(s.users[1].name, "ADMIN");
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    strcpy(s.users[1].name, "illegal/name");
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    memset(s.users[1].name,'x',sizeof(s.users[1].name));
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    memset(s.users[1].group,'g',sizeof(s.users[1].group));
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    s = example();
    s.users[1].group[0] = '\x01';
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_INVALID);
    assert(!s3_account_monitor_peek(&monitor,NULL));
    assert(monitor.baseline.count==2);
    puts("S3_ACCOUNT_INVALID_SNAPSHOTS_PASS");
}

static void transaction_oracle(void)
{
    s3_account_monitor_init(&monitor);
    users_snapshot_t s = example();
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_NOT_READY);
    assert(!s3_account_monitor_approve_baseline(&monitor,&s,false));
    s.validated_complete=0;
    assert(!s3_account_monitor_approve_baseline(&monitor,&s,true));
    s = example();
    assert(s3_account_monitor_approve_baseline(&monitor,&s,true));
    assert(!s3_account_monitor_approve_baseline(&monitor,&s,true));
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_NO_CHANGE);
    assert(!s3_account_monitor_ack(&monitor,1,true));
    reject_invalid_snapshots();

    users_snapshot_t next=s;
    add(&next,"guest","user");
    assert(s3_account_monitor_observe(&monitor,&next)==S3_MONITOR_STAGED);
    assert(monitor.baseline.count==2);
    assert(monitor.pending_count==1);
    s3_account_alert_t alert;
    must_peek(&monitor,S3_ALERT_ADDED,"guest",&alert);
    const uint64_t token=alert.token;
    assert(strcmp(alert.new_group,"user")==0);
    assert(!s3_account_monitor_ack(&monitor,token,false));
    assert(!s3_account_monitor_ack(&monitor,token+1,true));
    assert(!s3_account_monitor_ack(&monitor,0,true));
    assert(s3_account_monitor_observe(&monitor,&s)==S3_MONITOR_BUSY);
    assert(s3_account_monitor_observe(&monitor,&next)==S3_MONITOR_BUSY);
    must_peek(&monitor,S3_ALERT_ADDED,"guest",&alert);
    assert(alert.token==token);
    assert(monitor.baseline.count==2);
    assert(s3_account_monitor_ack(&monitor,token,true));
    assert(!s3_account_monitor_peek(&monitor,&alert));
    assert(monitor.baseline.count==3);
    assert(s3_account_monitor_observe(&monitor,&next)==S3_MONITOR_NO_CHANGE);
    assert(!s3_account_monitor_ack(&monitor,token,true));

    users_snapshot_t altered=next;
    altered.count=2; /* remove operator, keep admin & guest */
    altered.users[1]=next.users[2];
    add(&altered,"blue","admin");
    assert(s3_account_monitor_observe(&monitor,&altered)==S3_MONITOR_STAGED);
    assert(monitor.pending_count==2);
    must_peek(&monitor,S3_ALERT_REMOVED,"operator",&alert);
    assert(strcmp(alert.old_group,"user")==0);
    const uint64_t token2=alert.token;
    assert(s3_account_monitor_ack(&monitor,token2,true));
    assert(monitor.baseline.count==3); /* still old until all delivered */
    must_peek(&monitor,S3_ALERT_ADDED,"blue",&alert);
    const uint64_t token3=alert.token;
    assert(token3>token2);
    assert(!s3_account_monitor_ack(&monitor,token2,true));
    assert(!s3_account_monitor_ack(&monitor,token3,false));
    assert(monitor.baseline.count==3);
    assert(s3_account_monitor_ack(&monitor,token3,true));
    assert(monitor.baseline.count==3);
    assert(s3_account_monitor_observe(&monitor,&altered)==S3_MONITOR_NO_CHANGE);

    users_snapshot_t changed=altered;
    strcpy(changed.users[0].group,"supervisor");
    assert(s3_account_monitor_observe(&monitor,&changed)==S3_MONITOR_STAGED);
    must_peek(&monitor,S3_ALERT_CHANGED,"admin",&alert);
    assert(strcmp(alert.old_group,"admin")==0);
    assert(strcmp(alert.new_group,"supervisor")==0);
    assert(s3_account_monitor_ack(&monitor,alert.token,true));

    users_snapshot_t case_edit=changed;
    strcpy(case_edit.users[0].name,"ADMIN");
    assert(s3_account_monitor_observe(&monitor,&case_edit)==S3_MONITOR_STAGED);
    must_peek(&monitor,S3_ALERT_CHANGED,"ADMIN",&alert);
    assert(s3_account_monitor_ack(&monitor,alert.token,true));
    assert(s3_account_monitor_observe(&monitor,&case_edit)==S3_MONITOR_NO_CHANGE);
    puts("S3_ACCOUNT_TRANSACTION_ACK_ORACLE_PASS");
}

static void capacity_and_token(void)
{
    static users_snapshot_t old, next;
    old.validated_complete=next.validated_complete=1;
    for (size_t i=0;i<DAHUA_MAX_USERS;++i) {
        char n[32];
        snprintf(n,sizeof(n),"old%02zu",i);
        add(&old,n,"user");
        snprintf(n,sizeof(n),"new%02zu",i);
        add(&next,n,"user");
    }
    s3_account_monitor_init(&mass);
    assert(s3_account_monitor_approve_baseline(&mass,&old,true));
    assert(s3_account_monitor_observe(&mass,&next)==S3_MONITOR_STAGED);
    assert(mass.pending_count==S3_MONITOR_MAX_PENDING);
    s3_account_alert_t a;
    for (size_t i=0;i<S3_MONITOR_MAX_PENDING;++i) {
        assert(s3_account_monitor_peek(&mass,&a));
        if (i<DAHUA_MAX_USERS) assert(a.kind==S3_ALERT_REMOVED);
        else assert(a.kind==S3_ALERT_ADDED);
        assert(s3_account_monitor_ack(&mass,a.token,true));
    }
    assert(mass.baseline.count==DAHUA_MAX_USERS);
    assert(s3_account_monitor_observe(&mass,&next)==S3_MONITOR_NO_CHANGE);

    s3_account_monitor_init(&mass);
    assert(s3_account_monitor_approve_baseline(&mass,&old,true));
    mass.next_token=UINT64_MAX;
    assert(s3_account_monitor_observe(&mass,&next)==S3_MONITOR_EXHAUSTED);
    assert(mass.blocked);
    assert(mass.baseline.users[0].name[0]=='o');
    assert(!s3_account_monitor_peek(&mass,&a));
    assert(s3_account_monitor_observe(&mass,&next)==S3_MONITOR_NOT_READY);
    puts("S3_ACCOUNT_CAPACITY_EXHAUSTION_PASS");
}

int main(void)
{
    s3_account_monitor_init(NULL);
    assert(!s3_account_monitor_approve_baseline(NULL,NULL,true));
    assert(s3_account_monitor_observe(NULL,NULL)==S3_MONITOR_NOT_READY);
    assert(!s3_account_monitor_ack(NULL,1,true));
    transaction_oracle();
    capacity_and_token();
    puts("S3_ACCOUNT_MONITOR_HOST_PASS RAM-only; NO live Dahua/TG/ESP32");
    return 0;
}
