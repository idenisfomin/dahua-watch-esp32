idf_component_register(
    SRCS "main.c" "psram_test.c" "memory_profile.c" "psram_patterns.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_psram
)
