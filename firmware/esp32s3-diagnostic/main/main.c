#include "controller.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
void app_main(void){if(!controller_boot())return;for(;;){controller_pump();vTaskDelay(pdMS_TO_TICKS(10));}}
