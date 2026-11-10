idf_component_register(
    SRCS
      "main.c"
      "../../task_adapter.c"
      "../../lifecycle.c"
      "../../../p5/rtos_bridge.c"
      "../../../p5/owner.c"
      "../../../p4/coordinator.c"
      "../../../p3/freshness.c"
      "../../../p2/drain.c"
    INCLUDE_DIRS "../../.."
    REQUIRES freertos esp_timer esp_system
)
