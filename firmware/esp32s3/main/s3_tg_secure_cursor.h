#ifndef S3_TG_SECURE_CURSOR_H
#define S3_TG_SECURE_CURSOR_H

#include <stdint.h>
#include "esp_err.h"

/* ESP-IDF compile-only adapter for ALREADY-INITIALIZED encrypted guard_sec
 * NVS. Not invoked by current app_main. No secret/owner provisioning, no
 * NVS initialization, key generation, eFuse operations, or erase.
 *
 * Device-bound Secure Boot v2 + Flash Encryption release + HMAC NVS
 * Encryption are all required. Current sdkconfig lacks these and calls
 * return ESP_ERR_NOT_SUPPORTED without accessing NVS. Runtime check and
 * host mock do NOT prove hardware-protected rollback resistance.
 */
typedef struct {
    uint64_t provisioning_generation;
    int64_t owner_user_id;
    int64_t owner_private_chat_id;
} s3_tg_cursor_binding_t;

/* Reads already-written versioned record strictly bound to owner/gen.
 * Missing initial cursor is an error; only authenticated provisioning
 * outside this module may create one. No default 0, no -1 offset. */
esp_err_t s3_tg_secure_cursor_read(const s3_tg_cursor_binding_t *binding,
                                    uint64_t *update_id);

/* Monotonic update only. NVS commit + reopening and byte-identical readback.
 * If commit status or readback is ambiguous, returns error. Caller must
 * quarantine its owner; readback alone is not power-cut or anti-rollback HIL.
 */
esp_err_t s3_tg_secure_cursor_commit(const s3_tg_cursor_binding_t *binding,
                                      uint64_t update_id);

/* CONFIG/runtime and partition check only, NOT proof of existing keys,
 * provisioning, NVS integrity, trusted owner or durable power-cut. */
esp_err_t s3_tg_secure_cursor_preflight(void);

/* One-time initial cursor creation for a future verified owner provisioning
 * workflow only. NEVER call based on incoming getUpdates or untrusted RAM.
 * Refuses any existing key; no overwrite, repair, rewind, or network action.
 * Production admission still requires independent owner authentication,
 * provisioned generation, physical hardware gate and power-cut HIL.
 */
esp_err_t s3_tg_secure_cursor_seed_once(
    const s3_tg_cursor_binding_t *binding, uint64_t initial_cursor);

#endif
