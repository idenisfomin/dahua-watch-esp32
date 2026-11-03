#ifndef S3_N1B1_SECURE_STORAGE_H
#define S3_N1B1_SECURE_STORAGE_H
#include "esp_err.h"

/* Future HIL-only storage initialization.
 * Requires owner-authorized manufacturing and protected HMAC eFuse key.
 * NEVER called from current app_main. It may write NVS maintenance metadata;
 * do not invoke on an active board without separate hardware consent.
 * It does not establish owner identity or allow network admission.
 *
 * Returns failure if security config, keys or dedicated guard_sec NVS
 * partition is unavailable. No plaintext fallback and NO key generation.
 */
esp_err_t s3_n1b1_prepare_existing_secure_store(void);

#endif
