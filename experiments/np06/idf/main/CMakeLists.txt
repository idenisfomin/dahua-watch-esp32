idf_component_register(
    SRCS "main.c" "../../worker_contract.c" "../../sdk_worker.c"
    INCLUDE_DIRS "." "../.."
    PRIV_REQUIRES freertos
)
