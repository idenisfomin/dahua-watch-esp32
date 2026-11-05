idf_component_register(
    SRCS "main.c"
         "../../mpsc_owner.c" "../../sdk_queue.c"
         "../../../np04/owner_queue.c"
         "../../../np03/http_worker.c" "../../../np03/sdk_http_port.c"
         "../../../np02/executor_evidence.c"
         "../../../np01/transport_owner.c"
    INCLUDE_DIRS "." "../.." "../../../np04" "../../../np03" "../../../np02" "../../../np01"
    PRIV_REQUIRES freertos esp_http_client
)
