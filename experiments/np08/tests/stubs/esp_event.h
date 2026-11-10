#ifndef NP08_TEST_EVENT_H
#define NP08_TEST_EVENT_H
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
typedef const char *esp_event_base_t;
typedef void *esp_event_loop_handle_t;
typedef void *esp_event_handler_instance_t;
typedef unsigned TickType_t;
typedef void (*esp_event_handler_t)(void *arg,esp_event_base_t base,
                                   int32_t id,void *data);
typedef struct {
    int32_t queue_size;
    const char *task_name;
    unsigned task_priority;
    unsigned task_stack_size;
    int task_core_id;
} esp_event_loop_args_t;
esp_err_t esp_event_loop_create(const esp_event_loop_args_t *a,
                                esp_event_loop_handle_t *out);
esp_err_t esp_event_handler_instance_register_with(
    esp_event_loop_handle_t l,esp_event_base_t base,int32_t id,
    esp_event_handler_t handler,void *arg,esp_event_handler_instance_t *out);
esp_err_t esp_event_post_to(esp_event_loop_handle_t l,esp_event_base_t base,
                            int32_t id,const void *data,unsigned size,TickType_t ticks);
esp_err_t esp_event_loop_run(esp_event_loop_handle_t l,TickType_t ticks);
esp_err_t esp_event_handler_instance_unregister_with(
    esp_event_loop_handle_t l,esp_event_base_t base,int32_t id,
    esp_event_handler_instance_t instance);
esp_err_t esp_event_loop_delete(esp_event_loop_handle_t l);
#endif
