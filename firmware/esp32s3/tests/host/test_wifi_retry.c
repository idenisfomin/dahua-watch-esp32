#include "wifi_retry.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
int main(void)
{
    assert(wifi_retry_delay_ms(0)==0);
    assert(wifi_retry_delay_ms(1)==1000);
    assert(wifi_retry_delay_ms(2)==2000);
    assert(wifi_retry_delay_ms(3)==4000);
    assert(wifi_retry_delay_ms(4)==8000);
    assert(wifi_retry_delay_ms(5)==300000);
    assert(wifi_retry_delay_ms(99)==300000);
    assert(wifi_retry_delay_ms(UINT32_MAX)==300000);
    puts("WIFI_RETRY_POLICY_HOST_PASS");
}
