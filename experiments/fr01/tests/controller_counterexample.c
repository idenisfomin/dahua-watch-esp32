/* Exercise the actual G1.1 firmware TU. Source label exists ONLY in this test. */
#include <assert.h>
#include <string.h>
#include "../../../firmware/esp32s3-diagnostic/main/controller.c"
extern unsigned connect_calls;
static void command_line(const char *line){command c={0};strcpy(c.line,line);submit(&c);controller_pump();}
static void dispatch(obs_event event){record r={.event=event};assert(xQueueSend(eq,&r,0)==pdPASS);controller_pump();}
int main(void)
{
    assert(controller_boot());
    command_line("ARM TEST\n");command_line("JOIN fixture-test fixture-password\n");
    command_line("CONNECT\n");dispatch(O_CONNECTED);
    /* Source epoch=1 is known only to test scheduler at creation. */
    record old_got={.event=O_IP,.base=2,.id=IP_EVENT_STA_GOT_IP};
    command_line("DISCONNECT\n");dispatch(O_DISCONNECTED);
    command_line("MARK\n");dispatch(O_ACK);
    command_line("CONNECT\n");assert(connect_calls==2);
    assert(xQueueSend(eq,&old_got,0)==pdPASS);controller_pump();
    assert(state.validated&&state.ip&&!state.fault);
    puts("COUNTEREXAMPLE actual G1.1: old GOT created -> DISCONNECT -> ACK -> CONNECT2 -> old GOT -> snapshot validated=1; source UNKNOWN; firmware gate CLOSED");
    command_line("STOP\n");dispatch(O_IP);dispatch(O_CONNECTED);
    assert(!state.link&&!state.ip&&!state.validated);
    puts("FR01_CONTROLLER_COUNTEREXAMPLE_PASS: phase eligibility is not provenance");
}
