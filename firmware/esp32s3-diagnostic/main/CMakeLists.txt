idf_component_register(SRCS "main.c" "controller.c" "observer.c" INCLUDE_DIRS "." PRIV_REQUIRES esp_wifi esp_netif esp_event esp_timer freertos)
