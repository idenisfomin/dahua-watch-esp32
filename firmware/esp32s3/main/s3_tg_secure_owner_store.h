#ifndef S3_TG_SECURE_OWNER_STORE_H
#define S3_TG_SECURE_OWNER_STORE_H

#include "esp_err.h"
#include "s3_tg_bootstrap_model.h"

/* SDK v5.5.6 compile-only adapter: credentials in ALREADY-INITIALIZED
 * encrypted guard_sec NVS, namespace tg_owner/key bundle.
 * This is a storage primitive, NOT an owner authentication endpoint.
 *
 * It does NOT initialize partitions, generate HMAC/eFuse keys, configure
 * secure boot, flash encryption, or create a live Telegram task.
 *
 * Calling this on an insecure current S3 sdkconfig returns
 * ESP_ERR_NOT_SUPPORTED with NO NVS storage access. No plaintext fallback.
 *
 * One-time write only: an existing entry blocks. Rotation/recovery is
 * a separate owner-authenticated workflow, not auto-overwrite. NVS API
 * success does not establish anti-rollback/power-cut HIL correctness.
 */
esp_err_t s3_tg_secure_owner_write_once(const s3_tg_boot_record_t *record);

/* Caller owns out and MUST erase its token from RAM after use.
 * Returns a versioned complete verified record or error with out wiped.
 */
esp_err_t s3_tg_secure_owner_read(s3_tg_boot_record_t *out);

#endif
