#include "wifi_retry.h"
uint32_t wifi_retry_delay_ms(uint32_t failures)
{
    if (failures == 0U) return 0U;
    if (failures >= 5U) return 300000U;
    return (uint32_t)(1000U << (failures - 1U));
}
