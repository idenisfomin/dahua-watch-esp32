#pragma once
#include <stdbool.h>
#include <stdint.h>
/* O_IGNORED counts delivery without accepting a state transition. */
typedef enum { O_START,O_CONNECTED,O_DISCONNECTED,O_STOP,O_IP,O_LOST,O_ACK,O_ERROR,O_IGNORED } obs_event;
typedef struct { bool link,ip,validated,fault; uint32_t seq,attempt; } observer;
bool observe(observer *,obs_event);
