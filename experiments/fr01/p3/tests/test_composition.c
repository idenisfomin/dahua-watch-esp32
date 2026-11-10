/* Synthetic single-owner composition only. It deliberately cannot
 * authenticate TLS, correlate DHCP producers or close actual sockets. */
#include "../freshness.h"
#include "../../p2/drain.h"
#include <assert.h>
#include <stdio.h>

static bool permit_open(p3_owner *o,p2_drain *d,uint64_t now)
{
    return d_open(d,p3_lease_current(o,now),now);
}
static void revoke(p3_owner *o,p2_drain *d,p3_hint_kind reason,uint64_t now)
{
    p3_hint(o,reason,now);
    d_revoke(d,now);
}
int main(void)
{
    p3_owner o={0};p3_init(&o,0);
    p2_drain d={0};d_init(&d);
    p3_ticket probe_old,probe_new;
    d_ticket first,second,old_done;
    assert(p3_begin_attempt(&o,0));
    p3_hint(&o,P3_HINT_GOT_IP,1);
    assert(!permit_open(&o,&d,2)); /* old GOT + current snapshot alone */
    assert(p3_probe_start(&o,true,true,3,&probe_old));
    assert(!permit_open(&o,&d,4));
    revoke(&o,&d,P3_HINT_DISCONNECTED,5);
    assert(d.state==D_DRAINED);
    assert(!p3_probe_result(&o,probe_old,true,true,6));
    assert(!permit_open(&o,&d,6));
    assert(p3_begin_attempt(&o,7));
    assert(p3_probe_start(&o,true,true,8,&probe_new));
    assert(!p3_probe_result(&o,probe_old,true,true,9));
    assert(!permit_open(&o,&d,10));
    assert(p3_probe_result(&o,probe_new,true,true,11));
    assert(permit_open(&o,&d,12));
    assert(d_admit(&d,&first,13));
    old_done=first;
    revoke(&o,&d,P3_HINT_LOST_IP,14);
    assert(!d_admit(&d,&second,15));
    assert(!p3_probe_result(&o,probe_old,true,true,16));
    assert(!permit_open(&o,&d,17));
    d_complete(&d,first,true,18);
    assert(d.state==D_DRAINED);
    assert(p3_begin_attempt(&o,19));
    assert(p3_probe_start(&o,true,true,20,&probe_new));
    assert(p3_probe_result(&o,probe_new,true,true,21));
    assert(permit_open(&o,&d,22));
    assert(d_admit(&d,&second,23));
    d_complete(&d,old_done,true,24);
    assert(d.active==1);
    /* A lease does not automatically close drain; owner must revoke it. */
    p3_tick(&o,15021);
    assert(o.state==P3_OFFLINE);
    d_revoke(&d,15021);
    assert(d.state==D_DRAINING);
    d_complete(&d,second,true,15022);
    assert(d.state==D_DRAINED);
    puts("P3_P2_COMPOSITION_PASS tickets/revoke/lease; mock owner only");
    return 0;
}
