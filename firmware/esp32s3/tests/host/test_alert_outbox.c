#include "s3_alert_outbox.h"
#include "s3_telegram_delivery.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static s3_account_monitor_t monitor; /* deliberately not stack allocated */
static s3_alert_outbox_t outbox;
static s3_tg_buffers_t buffers;

static users_snapshot_t start(void)
{
    users_snapshot_t s={0};
    s.validated_complete=1; /* HOST ORACLE ONLY: live parser never produces 1 */
    s.count=1;
    strcpy(s.users[0].name,"admin");
    strcpy(s.users[0].group,"admin");
    return s;
}

static void add(users_snapshot_t *s,const char *n)
{
    assert(s->count<DAHUA_MAX_USERS);
    strcpy(s->users[s->count++].name,n);
}

static void prepare_one(void)
{
    users_snapshot_t base=start();
    users_snapshot_t next=base;
    add(&next,"guest");
    s3_account_monitor_init(&monitor);
    assert(s3_account_monitor_approve_baseline(&monitor,&base,true));
    assert(s3_account_monitor_observe(&monitor,&next)==S3_MONITOR_STAGED);
    s3_alert_outbox_init(&outbox,&monitor);
    assert(s3_alert_outbox_poll(&outbox,0)==S3_OUTBOX_READY);
    assert(monitor.baseline.count==1);
}

static s3_outbox_ticket_t claim_at(uint64_t now,const char *expected)
{
    s3_outbox_ticket_t t={0};
    s3_account_alert_t a={0};
    assert(s3_alert_outbox_claim(&outbox,now,&t,&a));
    assert(t.id!=0 && t.event_token==a.token);
    assert(strcmp(a.name,expected)==0);
    return t;
}

static void test_retry_and_ack(void)
{
    prepare_one();
    s3_outbox_ticket_t t=claim_at(0,"guest");
    s3_outbox_ticket_t ignored={0};
    s3_account_alert_t a;
    assert(!s3_alert_outbox_claim(&outbox,1,&ignored,&a));
    assert(!s3_alert_outbox_complete(&outbox,t,true,false,2));
    assert(monitor.baseline.count==1);
    assert(s3_alert_outbox_poll(&outbox,3)==S3_OUTBOX_IN_FLIGHT);
    t.id++;
    assert(!s3_alert_outbox_complete(&outbox,t,true,true,3));
    t.id--;
    assert(s3_alert_outbox_complete(&outbox,t,false,true,4));
    assert(monitor.baseline.count==1);
    assert(s3_alert_outbox_poll(&outbox,1003)==S3_OUTBOX_WAIT);
    assert(!s3_alert_outbox_claim(&outbox,1003,&ignored,&a));
    assert(s3_alert_outbox_poll(&outbox,1004)==S3_OUTBOX_READY);
    const s3_outbox_ticket_t second=claim_at(1004,"guest");
    assert(second.id!=t.id);
    assert(!s3_alert_outbox_complete(&outbox,t,true,true,1005));
    assert(s3_alert_outbox_complete(&outbox,second,true,true,1005));
    assert(monitor.baseline.count==2);
    assert(s3_alert_outbox_poll(&outbox,1006)==S3_OUTBOX_IDLE);
    assert(!s3_alert_outbox_complete(&outbox,second,true,true,1007));
    puts("OUTBOX_ACK_RETRY_WRONG_TICKET_PASS");
}

static void test_revocation_and_stall(void)
{
    prepare_one();
    s3_outbox_ticket_t t=claim_at(1,"guest");
    assert(!s3_alert_outbox_revoke(&outbox,(s3_outbox_ticket_t){9,9}));
    assert(s3_alert_outbox_revoke(&outbox,t));
    assert(s3_alert_outbox_poll(&outbox,2)==S3_OUTBOX_STALLED);
    assert(!s3_alert_outbox_complete(&outbox,t,true,false,3));
    assert(s3_alert_outbox_poll(&outbox,50000)==S3_OUTBOX_STALLED);
    assert(monitor.baseline.count==1);
    assert(s3_alert_outbox_complete(&outbox,t,true,true,50001));
    assert(s3_alert_outbox_poll(&outbox,51000)==S3_OUTBOX_WAIT);
    assert(s3_alert_outbox_poll(&outbox,51001)==S3_OUTBOX_READY);
    s3_outbox_ticket_t follow=claim_at(51001,"guest");
    assert(s3_alert_outbox_complete(&outbox,follow,true,true,51002));
    assert(monitor.baseline.count==2);

    prepare_one();
    t=claim_at(0,"guest");
    assert(s3_alert_outbox_poll(&outbox,14999)==S3_OUTBOX_IN_FLIGHT);
    assert(s3_alert_outbox_poll(&outbox,15000)==S3_OUTBOX_STALLED);
    s3_account_alert_t a={0};
    s3_outbox_ticket_t next={0};
    assert(!s3_alert_outbox_claim(&outbox,16000,&next,&a));
    assert(!s3_alert_outbox_complete(&outbox,t,true,false,16000));
    assert(!s3_alert_outbox_claim(&outbox,16001,&next,&a));
    assert(s3_alert_outbox_complete(&outbox,t,true,true,17000));
    assert(monitor.baseline.count==1);
    assert(s3_alert_outbox_poll(&outbox,18000)==S3_OUTBOX_READY);
    puts("OUTBOX_STALL_REVOKE_NOT_RETIRED_PASS");
}

static void test_exhaustion(void)
{
    prepare_one();
    const uint64_t expected_backoff[]={
        UINT64_C(1000),UINT64_C(2000),UINT64_C(4000),
        UINT64_C(8000),UINT64_C(16000),UINT64_C(32000),
        UINT64_C(60000)
    };
    uint64_t now=0;
    s3_outbox_ticket_t old={0};
    for(unsigned n=0;n<S3_OUTBOX_MAX_ATTEMPTS;++n) {
        const s3_outbox_ticket_t t=claim_at(now,"guest");
        assert(t.id>old.id);
        assert(!s3_alert_outbox_complete(&outbox,old,true,true,now));
        assert(s3_alert_outbox_complete(&outbox,t,false,true,now));
        old=t;
        assert(monitor.baseline.count==1);
        if(n+1<S3_OUTBOX_MAX_ATTEMPTS) {
            assert(outbox.failures==(uint8_t)(n+1));
            assert(s3_alert_outbox_poll(&outbox,now)==S3_OUTBOX_WAIT);
            now+=expected_backoff[n];
            assert(s3_alert_outbox_poll(&outbox,now)==S3_OUTBOX_READY);
        }
    }
    assert(s3_alert_outbox_poll(&outbox,now+100000)==S3_OUTBOX_EXHAUSTED);
    s3_outbox_ticket_t ticket={0};
    s3_account_alert_t event={0};
    assert(!s3_alert_outbox_claim(&outbox,now+100001,&ticket,&event));
    assert(monitor.pending_count==1 && monitor.baseline.count==1);
    assert(outbox.failures==S3_OUTBOX_MAX_ATTEMPTS);
    puts("OUTBOX_8_ATTEMPTS_NO_DROP_PASS");
}

static void test_two_alerts(void)
{
    users_snapshot_t base=start(),next=base;
    add(&next,"guest");
    add(&next,"operator");
    s3_account_monitor_init(&monitor);
    assert(s3_account_monitor_approve_baseline(&monitor,&base,true));
    assert(s3_account_monitor_observe(&monitor,&next)==S3_MONITOR_STAGED);
    s3_alert_outbox_init(&outbox,&monitor);
    s3_outbox_ticket_t t=claim_at(0,"guest");
    assert(s3_alert_outbox_complete(&outbox,t,true,true,1));
    assert(monitor.baseline.count==1);
    assert(outbox.failures==0);
    t=claim_at(2,"operator");
    assert(s3_alert_outbox_complete(&outbox,t,true,true,3));
    assert(monitor.baseline.count==3);
    assert(s3_alert_outbox_poll(&outbox,4)==S3_OUTBOX_IDLE);
    puts("OUTBOX_MULTI_EVENT_TRANSACTION_PASS");
}

static void test_fail_closed(void)
{
    s3_account_monitor_init(&monitor);
    s3_alert_outbox_init(&outbox,&monitor);
    assert(s3_alert_outbox_poll(&outbox,0)==S3_OUTBOX_NOT_READY);
    s3_alert_outbox_init(&outbox,NULL);
    assert(s3_alert_outbox_poll(&outbox,1)==S3_OUTBOX_NOT_READY);
    prepare_one();
    (void)s3_alert_outbox_poll(&outbox,100);
    assert(s3_alert_outbox_poll(&outbox,99)==S3_OUTBOX_FAULT);
    s3_outbox_ticket_t t={0};
    s3_account_alert_t a={0};
    assert(!s3_alert_outbox_claim(&outbox,100,&t,&a));
    assert(monitor.baseline.count==1);

    prepare_one();
    outbox.next_ticket=UINT64_MAX;
    assert(!s3_alert_outbox_claim(&outbox,0,&t,&a));
    assert(s3_alert_outbox_poll(&outbox,1)==S3_OUTBOX_FAULT);
    assert(monitor.baseline.count==1);

    prepare_one();
    monitor.blocked=true;
    assert(s3_alert_outbox_poll(&outbox,0)==S3_OUTBOX_FAULT);
    assert(monitor.baseline.count==1);

    prepare_one();
    assert(!s3_alert_outbox_claim(&outbox,UINT64_MAX-4,&t,&a));
    assert(s3_alert_outbox_poll(&outbox,UINT64_MAX-3)==S3_OUTBOX_FAULT);
    assert(monitor.baseline.count==1);

    prepare_one();
    t=claim_at(0,"guest");
    /* External illegal direct M1 ACK: outbox sees M1 head disappear. */
    assert(s3_account_monitor_ack(&monitor,t.event_token,true));
    assert(!s3_alert_outbox_complete(&outbox,t,true,true,1));
    assert(s3_alert_outbox_poll(&outbox,2)==S3_OUTBOX_FAULT);
    puts("OUTBOX_CLOCK_TICKET_EXTERNAL_MUTATION_FAIL_CLOSED_PASS");
}

static const char bot_ok[]=
    "{\"ok\":true,\"result\":{\"message_id\":11,\"chat\":{\"id\":-100123}}}";
static const char bot_bad[]=
    "{\"ok\":true,\"result\":{\"message_id\":11,\"chat\":{\"id\":-100124}}}";
typedef struct {const char *response;unsigned calls;} send_mock_t;
static bool mock_send(void *p,const char *token,
                      const char *json,size_t json_len,
                      char *response,size_t cap,size_t *response_len)
{
    send_mock_t *mock=p;
    ++mock->calls;
    assert(strcmp(token,"12345:MOCK_ONLY")==0);
    assert(json_len>10 && json[0]=='{');
    size_t n=strlen(mock->response);
    assert(n<cap);
    memcpy(response,mock->response,n);
    *response_len=n;
    return true;
}

static void test_with_M2A_verified_ack(void)
{
    prepare_one();
    s3_outbox_ticket_t t=claim_at(0,"guest");
    send_mock_t mock={bot_bad,0};
    bool delivered=s3_tg_send_once(mock_send,&mock,
                      "12345:MOCK_ONLY","-100123",
                      "Dahua account ADDED: guest",&buffers);
    assert(!delivered);
    assert(s3_alert_outbox_complete(&outbox,t,delivered,true,1));
    assert(monitor.baseline.count==1);
    assert(s3_alert_outbox_poll(&outbox,1000)==S3_OUTBOX_WAIT);
    mock.response=bot_ok;
    t=claim_at(1001,"guest");
    delivered=s3_tg_send_once(mock_send,&mock,
                      "12345:MOCK_ONLY","-100123",
                      "Dahua account ADDED: guest",&buffers);
    assert(delivered);
    assert(s3_alert_outbox_complete(&outbox,t,delivered,true,1002));
    assert(monitor.baseline.count==2);
    assert(mock.calls==2);
    puts("OUTBOX_M2A_STRICT_BOT_ACK_INTEGRATION_PASS");
}

int main(void)
{
    test_retry_and_ack();
    test_revocation_and_stall();
    test_exhaustion();
    test_two_alerts();
    test_fail_closed();
    test_with_M2A_verified_ack();
    puts("S3_M2B1_OUTBOX_HOST_PASS: RAM-only, no hardware network");
    return 0;
}
