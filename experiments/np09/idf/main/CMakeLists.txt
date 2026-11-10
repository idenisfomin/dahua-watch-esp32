idf_component_register(
    SRCS "main.c" "../../hil_probe.c" "../../h03_probe.c" "../../h04_probe.c"
         "../../h05_probe.c"
         "../../../np08/loop_owner.c"
         "../../../np08/sdk_owned_loop.c"
         "../../../np06/worker_contract.c"
    INCLUDE_DIRS "." "../.." "../../../np08" "../../../np06" "../../../np01"
    PRIV_REQUIRES esp_event esp_system heap freertos
)
