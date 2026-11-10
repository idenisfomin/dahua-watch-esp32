#include "s3_n1b_security_gate.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static s3_n1b_evidence_t all_yes(void)
{
    s3_n1b_evidence_t e = {
        S3_N1B_YES, S3_N1B_YES, S3_N1B_YES, S3_N1B_YES,
        S3_N1B_YES, S3_N1B_YES, S3_N1B_YES
    };
    return e;
}

static void set_field(s3_n1b_evidence_t *e,size_t idx,
                      s3_n1b_evidence_value_t value)
{
    switch (idx) {
        case 0: e->secure_boot=value; break;
        case 1: e->flash_encryption=value; break;
        case 2: e->flash_release_mode=value; break;
        case 3: e->nvs_encryption=value; break;
        case 4: e->protected_key_source=value; break;
        case 5: e->authenticated_owner=value; break;
        case 6: e->verified_secure_readback=value; break;
        default: assert(false);
    }
}

static void test_matrix(void)
{
    const s3_n1b_decision_t deny[] = {
        S3_N1B_DENY_SECURE_BOOT,
        S3_N1B_DENY_FLASH_ENCRYPTION,
        S3_N1B_DENY_FLASH_RELEASE,
        S3_N1B_DENY_NVS_ENCRYPTION,
        S3_N1B_DENY_KEY_SOURCE,
        S3_N1B_DENY_OWNER,
        S3_N1B_DENY_SECURE_READBACK
    };
    const size_t fields = sizeof(deny)/sizeof(deny[0]);
    assert(fields == 7);
    assert(s3_n1b_evaluate(NULL) == S3_N1B_DENY_INVALID);

    s3_n1b_evidence_t empty;
    memset(&empty, 0xff, sizeof(empty));
    s3_n1b_evidence_reset(&empty);
    assert(s3_n1b_evaluate(&empty) == S3_N1B_DENY_SECURE_BOOT);
    s3_n1b_evidence_reset(NULL);
    for (size_t i=0; i<fields; ++i) {
        s3_n1b_evidence_t e=all_yes();
        assert(s3_n1b_evaluate(&e) == S3_N1B_ALLOW_MODEL_ONLY);
        set_field(&e,i,S3_N1B_NO);
        assert(s3_n1b_evaluate(&e) == deny[i]);
        set_field(&e,i,S3_N1B_UNKNOWN);
        assert(s3_n1b_evaluate(&e) == deny[i]);
        set_field(&e,i,(s3_n1b_evidence_value_t)2);
        assert(s3_n1b_evaluate(&e) == S3_N1B_DENY_INVALID);
        set_field(&e,i,(s3_n1b_evidence_value_t)255);
        assert(s3_n1b_evaluate(&e) == S3_N1B_DENY_INVALID);
        set_field(&e,i,S3_N1B_YES);
        assert(s3_n1b_evaluate(&e) == S3_N1B_ALLOW_MODEL_ONLY);
    }

    /* Every partial prefix of evidence must remain denied. */
    s3_n1b_evidence_t partial={0};
    for (size_t i=0; i<fields; ++i) {
        set_field(&partial,i,S3_N1B_YES);
        assert(s3_n1b_evaluate(&partial) ==
            ((i+1==fields) ? S3_N1B_ALLOW_MODEL_ONLY : deny[i+1]));
    }
    /* Random single-field corruption must never pass the gate. */
    for (unsigned j=0; j<4096; ++j) {
        s3_n1b_evidence_t e=all_yes();
        unsigned idx=(j*11U)%7U;
        s3_n1b_evidence_value_t corrupt=(s3_n1b_evidence_value_t)(2U + (j%250U));
        if (corrupt == S3_N1B_YES) corrupt=(s3_n1b_evidence_value_t)4;
        set_field(&e,idx,corrupt);
        assert(s3_n1b_evaluate(&e)==S3_N1B_DENY_INVALID);
    }
    puts("S3_N1B0_GATE_MATRIX_PASS 4096 corruptions");
}
int main(void) {test_matrix();return 0;}
