/* Host-only fake ESP-IDF. NO hardware, sockets, RTOS or real event loop.
 * Synthetic output goes through the real NP09 C candidate and is then
 * independently parsed by validate_transcript.py. */
#include "../hil_probe.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "freertos/task.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static struct {
    esp_event_handler_t callback;
    void *context;
    esp_event_base_t base;
    int32_t event_id;
    unsigned queued;
    int registered, created, in_callback;
} mock;

static int owner_mark, other_mark, instance_mark;
static const char *fault_mode;

static int inject(const char *name) {
    return fault_mode!=NULL && strcmp(fault_mode,name)==0;
}
esp_err_t esp_event_loop_create(const esp_event_loop_args_t *args,
                                esp_event_loop_handle_t *handle) {
    if(args==NULL || handle==NULL || args->queue_size!=8 ||
       args->task_name!=NULL || inject("create"))
        return ESP_FAIL;
    mock.created=1;
    *handle=&mock;
    return ESP_OK;
}
esp_err_t esp_event_handler_instance_register_with(
    esp_event_loop_handle_t loop,esp_event_base_t base,int32_t id,
    esp_event_handler_t handler,void *ctx,esp_event_handler_instance_t *out) {
    if(loop!=&mock || base==NULL || handler==NULL || ctx==NULL ||
       id!=7 || out==NULL || inject("register")) return ESP_FAIL;
    mock.callback=handler;
    mock.context=ctx;
    mock.base=base;
    mock.event_id=id;
    mock.registered=1;
    *out=&instance_mark;
    return ESP_OK;
}
esp_err_t esp_event_post_to(esp_event_loop_handle_t loop,esp_event_base_t base,
                            int32_t id,const void *data,unsigned size,
                            TickType_t ticks) {
    if(loop!=&mock || !mock.registered ||
       base!=mock.base || id!=mock.event_id ||
       data!=NULL || size!=0 || ticks!=0 ||
       inject("post") || mock.queued>=8U)
       return ESP_FAIL;
    ++mock.queued;
    return ESP_OK;
}
esp_err_t esp_event_loop_run(esp_event_loop_handle_t loop,TickType_t ticks) {
    if(loop!=&mock || ticks!=0 || inject("dispatch"))
        return ESP_FAIL;
    if(mock.queued!=1U || mock.callback==NULL)
        return ESP_FAIL;
    mock.queued=0;
    if(!inject("drop_callback")) {
        mock.in_callback=1;
        mock.callback(mock.context,mock.base,mock.event_id,NULL);
        mock.in_callback=0;
    }
    return ESP_OK;
}
esp_err_t esp_event_handler_instance_unregister_with(
    esp_event_loop_handle_t loop,esp_event_base_t base,int32_t id,
    esp_event_handler_instance_t instance) {
    if(loop!=&mock || base!=mock.base || id!=mock.event_id ||
       instance!=&instance_mark || !mock.registered ||
       inject("unregister")) return ESP_FAIL;
    mock.registered=0;
    return ESP_OK;
}
esp_err_t esp_event_loop_delete(esp_event_loop_handle_t loop) {
    if(loop!=&mock || !mock.created || mock.registered ||
       inject("delete")) return ESP_FAIL;
    mock.created=0;
    return ESP_OK;
}
TaskHandle_t xTaskGetCurrentTaskHandle(void) {
    return mock.in_callback && inject("wrong_task") ?
           &other_mark : &owner_mark;
}
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t handle) {
    return handle==NULL ? 2700U : 0U;
}
uint32_t esp_get_free_internal_heap_size(void) {
    return inject("zero_metric") ? 0U : 200000U;
}
uint32_t esp_get_free_heap_size(void) {return 300000U;}
uint32_t esp_get_minimum_free_heap_size(void) {return 280000U;}
size_t heap_caps_get_largest_free_block(uint32_t caps) {
    return caps==MALLOC_CAP_INTERNAL ? 150000U : 0U;
}
int main(void) {
    fault_mode=getenv("NP09_MOCK_FAILURE");
    return np09_hil_run()==0 ? 0 : 1;
}
