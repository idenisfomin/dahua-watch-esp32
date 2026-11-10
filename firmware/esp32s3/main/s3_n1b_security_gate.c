#include "s3_n1b_security_gate.h"

#include <string.h>

void s3_n1b_evidence_reset(s3_n1b_evidence_t *evidence)
{
    if (evidence) memset(evidence, 0, sizeof(*evidence));
}

static bool valid(s3_n1b_evidence_value_t value)
{
    return value == S3_N1B_UNKNOWN ||
           value == S3_N1B_NO ||
           value == S3_N1B_YES;
}

s3_n1b_decision_t s3_n1b_evaluate(const s3_n1b_evidence_t *evidence)
{
    if (!evidence ||
        !valid(evidence->secure_boot) ||
        !valid(evidence->flash_encryption) ||
        !valid(evidence->flash_release_mode) ||
        !valid(evidence->nvs_encryption) ||
        !valid(evidence->protected_key_source) ||
        !valid(evidence->authenticated_owner) ||
        !valid(evidence->verified_secure_readback))
        return S3_N1B_DENY_INVALID;

    if (evidence->secure_boot != S3_N1B_YES)
        return S3_N1B_DENY_SECURE_BOOT;
    if (evidence->flash_encryption != S3_N1B_YES)
        return S3_N1B_DENY_FLASH_ENCRYPTION;
    if (evidence->flash_release_mode != S3_N1B_YES)
        return S3_N1B_DENY_FLASH_RELEASE;
    if (evidence->nvs_encryption != S3_N1B_YES)
        return S3_N1B_DENY_NVS_ENCRYPTION;
    if (evidence->protected_key_source != S3_N1B_YES)
        return S3_N1B_DENY_KEY_SOURCE;
    if (evidence->authenticated_owner != S3_N1B_YES)
        return S3_N1B_DENY_OWNER;
    if (evidence->verified_secure_readback != S3_N1B_YES)
        return S3_N1B_DENY_SECURE_READBACK;
    return S3_N1B_ALLOW_MODEL_ONLY;
}
