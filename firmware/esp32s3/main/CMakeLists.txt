idf_component_register(
    SRCS "main.c" "psram_test.c" "memory_profile.c" "psram_patterns.c"
         "dahua_snapshot.c" "wifi_retry.c" "dahua_default_auth.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_psram json mbedtls
)
