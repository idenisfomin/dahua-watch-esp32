idf_component_register(
    SRCS "main.c" "../../loop_owner.c" "../../sdk_owned_loop.c"
         "../../../np06/worker_contract.c"
    INCLUDE_DIRS "." "../.." "../../../np06" "../../../np01"
    PRIV_REQUIRES esp_event
)
