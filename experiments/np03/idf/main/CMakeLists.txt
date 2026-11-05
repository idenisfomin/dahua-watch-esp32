idf_component_register(
    SRCS
        "main.c"
        "../../http_worker.c"
        "../../sdk_http_port.c"
        "../../../np02/executor_evidence.c"
        "../../../np01/transport_owner.c"
    INCLUDE_DIRS "." "../.." "../../../np01" "../../../np02"
    PRIV_REQUIRES esp_http_client
)
