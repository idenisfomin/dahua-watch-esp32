#ifndef S3_N1B2_STORE_MODEL_H
#define S3_N1B2_STORE_MODEL_H

#include "s3_n1b_security_gate.h"
#include <stdbool.h>
#include <stdint.h>

/*
 * HOST-ONLY LIFECYCLE MODEL. No production admission token is returned.
 * Input evidence and callbacks can be faked; passing this gate does not
 * establish genuine identity, NVS durability, cryptography or anti-rollback.
 * No ESP-IDF calls, no secrets, no Flash/eFuse operations in this module.
 */
#define S3_N1B2_PARTITION_LABEL "guard_sec"
#define S3_N1B2_LABEL_CAP 16U

typedef struct {
    s3_n1b_evidence_t posture;
    char partition_label[S3_N1B2_LABEL_CAP];
    uint32_t partition_size;
    uint32_t required_partition_size; /* externally planned, not verified */
    bool nvs_subtype_verified;
    bool key_purpose_verified;
    bool device_binding_verified;
    bool owner_binding_verified;
    bool entropy_verified;
} s3_n1b2_model_inputs_t;

typedef enum {
    S3_N1B2_DENY_INVALID = 0,
    S3_N1B2_DENY_POSTURE,
    S3_N1B2_DENY_PARTITION,
    S3_N1B2_DENY_KEY,
    S3_N1B2_DENY_BINDING,
    S3_N1B2_DENY_ENTROPY,
    S3_N1B2_DENY_STATE,
    S3_N1B2_BLOCKED_IO,
    S3_N1B2_BLOCKED_AMBIGUOUS,
    S3_N1B2_BLOCKED_CLEANUP,
    S3_N1B2_MODEL_ONLY
} s3_n1b2_model_result_t;

typedef enum {
    S3_N1B2_IO_OK = 0,
    S3_N1B2_IO_FAILED,
    S3_N1B2_IO_AMBIGUOUS
} s3_n1b2_model_io_t;

typedef struct {
    /* register_existing sets acquired even on failed/partial registration. */
    s3_n1b2_model_io_t (*register_existing)(void *ctx, bool *acquired);
    s3_n1b2_model_io_t (*read_security_cfg)(void *ctx);
    s3_n1b2_model_io_t (*init_secure_partition)(void *ctx);
    s3_n1b2_model_io_t (*deregister)(void *ctx);
    void *ctx;
} s3_n1b2_model_ops_t;

typedef enum {
    S3_N1B2_MODEL_CLOSED = 0,
    S3_N1B2_MODEL_OPEN_FAKE,
    S3_N1B2_MODEL_BLOCKED
} s3_n1b2_model_state_t;

typedef struct {
    s3_n1b2_model_state_t state;
    s3_n1b2_model_result_t last_result;
} s3_n1b2_store_model_t;

/* For new encryption require separately verified entropy. For read-only open
 * entropy is not an admission requirement. Both outcomes remain MODEL_ONLY. */
s3_n1b2_model_result_t s3_n1b2_model_preflight(
    const s3_n1b2_model_inputs_t *input, bool for_new_nonce);
void s3_n1b2_model_reset(s3_n1b2_store_model_t *store);
/* Reset is a test-fixture operation, NOT recovery from a blocked real store.
 * Never use it to bypass recovery of persisted data. */
s3_n1b2_model_result_t s3_n1b2_model_open(
    s3_n1b2_store_model_t *store, const s3_n1b2_model_inputs_t *input,
    const s3_n1b2_model_ops_t *ops);
s3_n1b2_model_result_t s3_n1b2_model_close(s3_n1b2_store_model_t *store);

/* Deliberately always false: fake providers cannot authorize production. */
bool s3_n1b2_model_production_admitted(const s3_n1b2_store_model_t *store);

#endif
