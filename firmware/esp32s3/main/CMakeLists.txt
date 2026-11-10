idf_component_register(
    SRCS "main.c" "psram_test.c" "memory_profile.c" "psram_patterns.c"
         "dahua_snapshot.c" "s3_provisioning_policy.c" "s3_n1b_security_gate.c" "s3_n1b_security_gate_espidf.c" "s3_n1b1_secure_storage.c" "s3_n1b2_store_model.c" "s3_n2b_recovery.c" "s3_n2b1_codec.c" "s3_n2b2_envelope.c" "s3_n2b2_tx.c" "s3_n2b2_mbedtls.c" "s3_account_monitor.c" "s3_autodelete_model.c" "s3_n2_checkpoint.c" "s3_alert_outbox.c" "s3_telegram_delivery.c" "s3_telegram_https.c" "s3_tg_commands.c" "s3_tg_updates_https.c" "s3_tg_command_worker.c" "s3_tg_owner_loop.c" "s3_tg_owner_service_espidf.c" "s3_tg_secure_cursor.c" "s3_tg_owner_auth.c" "s3_tg_owner_auth_espidf.c" "s3_tg_recovery.c" "s3_tg_bootstrap_model.c" "s3_tg_secure_owner_store.c" "s3_tg_bot_menu.c" "s3_tg_bot_menu_https.c" "wifi_retry.c" "wifi_link_state.c" "wifi_sta_service.c" "dahua_default_auth.c" "dahua_rpc2_client.c" "dahua_rpc2_https.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES efuse esp_hw_support nvs_flash nvs_sec_provider spi_flash bootloader_support esp_psram json mbedtls esp_http_client esp_timer esp_wifi esp_netif esp_event freertos
)
