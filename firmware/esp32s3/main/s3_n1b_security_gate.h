#ifndef S3_N1B_SECURITY_GATE_H
#define S3_N1B_SECURITY_GATE_H

#include <stdbool.h>
#include <stdint.h>

/* Preflight-only typed evidence. DOES NOT attest identity or authenticate the
 * evidence source. NO secrets, eFuse writes, NVS writes or network access.
 * This gate is NOT a replacement for a trusted provisioning backend. */
typedef enum {
    S3_N1B_UNKNOWN = 0,
    S3_N1B_NO = 1,
    S3_N1B_YES = 3
} s3_n1b_evidence_value_t;

typedef struct {
    s3_n1b_evidence_value_t secure_boot;
    s3_n1b_evidence_value_t flash_encryption;
    s3_n1b_evidence_value_t flash_release_mode;
    s3_n1b_evidence_value_t nvs_encryption;
    s3_n1b_evidence_value_t protected_key_source;
    s3_n1b_evidence_value_t authenticated_owner;
    s3_n1b_evidence_value_t verified_secure_readback;
} s3_n1b_evidence_t;

typedef enum {
    S3_N1B_DENY_INVALID = 0,
    S3_N1B_DENY_SECURE_BOOT,
    S3_N1B_DENY_FLASH_ENCRYPTION,
    S3_N1B_DENY_FLASH_RELEASE,
    S3_N1B_DENY_NVS_ENCRYPTION,
    S3_N1B_DENY_KEY_SOURCE,
    S3_N1B_DENY_OWNER,
    S3_N1B_DENY_SECURE_READBACK,
    S3_N1B_ALLOW_MODEL_ONLY
} s3_n1b_decision_t;

void s3_n1b_evidence_reset(s3_n1b_evidence_t *evidence);
/* ALLOW_MODEL_ONLY means only that a synthetic evidence vector is consistent.
 * Never use it by itself to enable production network/secret access. */
s3_n1b_decision_t s3_n1b_evaluate(const s3_n1b_evidence_t *evidence);

/* Read-only SDK posture sample. It intentionally leaves NVS initialization,
 * owner authorization, protected keys and verified readback UNKNOWN.
 * app_main does NOT call this. No Flash/eFuse/NVS mutation is performed. */
void s3_n1b_sdk_probe_readonly(s3_n1b_evidence_t *evidence);

#endif
