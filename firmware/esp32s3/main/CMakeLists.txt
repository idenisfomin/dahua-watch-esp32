idf_component_register(
    SRCS "main.c" "psram_test.c" "memory_profile.c" "psram_patterns.c"
         "dahua_snapshot.c" "s3_provisioning_policy.c" "s3_n1b_security_gate.c" "s3_n1b_security_gate_espidf.c" "s3_account_monitor.c" "s3_n2_checkpoint.c" "s3_alert_outbox.c" "s3_telegram_delivery.c" "s3_telegram_https.c" "wifi_retry.c" "wifi_link_state.c" "wifi_sta_service.c" "dahua_default_auth.c" "dahua_rpc2_client.c" "dahua_rpc2_https.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bootloader_support esp_psram json mbedtls esp_http_client esp_timer esp_wifi esp_netif esp_event freertos
)
