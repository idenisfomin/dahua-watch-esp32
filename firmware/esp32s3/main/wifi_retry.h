#pragma once
#include <stdint.h>
/* One-second initial delay; five failures trigger a five-minute pause. */
uint32_t wifi_retry_delay_ms(uint32_t consecutive_failures);
