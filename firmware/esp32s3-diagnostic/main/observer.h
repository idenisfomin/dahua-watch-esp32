#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef enum { O_START,O_CONNECTED,O_DISCONNECTED,O_STOP,O_IP,O_LOST,O_ACK,O_ERROR } obs_event;
typedef struct { bool link,ip,validated,fault; uint32_t seq,attempt; } observer;
bool observe(observer *,obs_event);
