#ifndef S3_N2B2_TX_H
#define S3_N2B2_TX_H
#include "s3_n2b2_envelope.h"

/* External single-owner store + nonce + protected-floor callbacks.
 * All mock callbacks are FAKE; no durability/security conclusions follow.
 * No allocation; workspace must be statically allocated, not task stack.
 * No production admission/export and no live-state mutation. */
typedef enum {
    S3_N2B2_IO_OK = 0,
    S3_N2B2_IO_MISSING,
    S3_N2B2_IO_FAILURE,
    S3_N2B2_IO_AMBIGUOUS
} s3_n2b2_io_t;

typedef struct {
    s3_n2b2_io_t (*read)(void *ctx, unsigned slot, unsigned kind,
                        uint8_t *dst, size_t capacity, size_t *length);
    s3_n2b2_io_t (*write)(void *ctx, unsigned slot, unsigned kind,
                         const uint8_t *src, size_t length);
    /* Durably clear only the OLD marker on the alternate slot, then
     * verify it is absent before overwriting old record. Failure blocks. */
    s3_n2b2_io_t (*erase_marker)(void *ctx, unsigned slot);
    /* Each successful reserve MUST consume a unique nonce durably
     * before seal, even if power is subsequently lost. Fake-only now. */
    s3_n2b2_io_t (*reserve_nonce)(void *ctx,
                                 uint8_t nonce[S3_N2B2_NONCE]);
    /* Independently protected floor, NOT derived from the same Flash slots. */
    s3_n2b2_io_t (*read_floor)(void *ctx, uint64_t *floor);
    s3_n2b2_io_t (*advance_floor)(void *ctx, uint64_t old_floor,
                                 uint64_t new_floor);
    void *ctx;
} s3_n2b2_store_port_t;

typedef struct {
    uint8_t record[S3_N2B2_MAX_ENVELOPE];
    uint8_t io_buffer[S3_N2B2_MAX_ENVELOPE];
    uint8_t marker[S3_N2B2_MARKER_MAX];
    uint8_t plaintext[S3_N2B1_MAX_BYTES];
    s3_account_monitor_t decoded;  /* scratch */
    s3_account_monitor_t recovered;/* not live */
} s3_n2b2_workspace_t;

typedef enum {
    S3_N2B2_MODEL_BLOCKED = 0,
    S3_N2B2_MODEL_EMPTY,
    S3_N2B2_MODEL_RECOVERED,
    S3_N2B2_MODEL_COMMITTED
} s3_n2b2_model_result_t;

typedef struct {
    uint64_t generation;
    unsigned slot;
    bool valid;
} s3_n2b2_position_t;

typedef struct {
    const s3_n2b2_identity_t *identity;
    const s3_n2b2_crypto_t *crypto;
    const s3_n2b2_store_port_t *store;
    s3_n2b2_workspace_t *work;
    bool blocked;
    bool test_fixture_fresh; /* fake only; MUST NOT control production */
} s3_n2b2_model_t;

/* initialize explicitly on each host simulated boot; always MODEL ONLY.
 * No method in this module authorizes Flash writes or production ACK. */
bool s3_n2b2_model_init(s3_n2b2_model_t *model,
                       const s3_n2b2_identity_t *identity,
                       const s3_n2b2_crypto_t *crypto,
                       const s3_n2b2_store_port_t *store,
                       s3_n2b2_workspace_t *work, bool test_fixture_fresh);
s3_n2b2_model_result_t s3_n2b2_model_recover(
    s3_n2b2_model_t *model, s3_n2b2_position_t *position);

/* proposed and recovered are external scratch objects, never live.
 * Committed only if fake authenticated readback + fake floor pass.
 * No write retries and sticky block after any error. */
s3_n2b2_model_result_t s3_n2b2_model_commit(
    s3_n2b2_model_t *model, const s3_account_monitor_t *proposed,
    const s3_n2b2_position_t *current, s3_n2b2_position_t *next);
bool s3_n2b2_model_production_admitted(const s3_n2b2_model_t *model);
#endif
