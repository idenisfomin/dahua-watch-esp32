#ifndef S3_N2B_RECOVERY_H
#define S3_N2B_RECOVERY_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define S3_N2B_SLOTS 2U
#define S3_N2B_TAG_SIZE 16U

/* OFFLINE two-slot recovery model, NOT encrypted NVS or durable storage.
 * An external trusted AEAD verifier MUST bind all fields, slot identity,
 * schema, and domain separation to the tag. Mock callbacks are test-only.
 * Trusted anti-rollback floor and owner epoch must originate from elsewhere. */
typedef enum {
    S3_N2B_EMPTY = 0,
    S3_N2B_PREPARED = 1,
    S3_N2B_COMMITTED = 2
} s3_n2b_slot_state_t;

typedef struct {
    uint32_t schema;
    s3_n2b_slot_state_t state;
    uint64_t epoch;
    uint64_t generation;
    uint64_t checkpoint_id; /* fixture surrogate, not actual M1 payload */
    uint8_t tag[S3_N2B_TAG_SIZE];
} s3_n2b_slot_t;

#define S3_N2B_SCHEMA 1U

typedef bool (*s3_n2b_verify_fn)(const s3_n2b_slot_t *slot,
                                 unsigned slot_index, void *ctx);

typedef enum {
    S3_N2B_RECOVER_EMPTY = 0,
    S3_N2B_RECOVER_OK,
    S3_N2B_RECOVER_BLOCKED
} s3_n2b_recover_result_t;

typedef struct {
    bool valid;
    unsigned selected_slot;
    uint64_t generation;
    uint64_t checkpoint_id;
} s3_n2b_recovered_t;

/* A missing, tampered, or invalid newer committed slot BLOCKS recovery.
 * Uncommitted PREPARED records never advance the checkpoint.
 * Explicit trusted_floor=0 means fresh, externally proven empty storage. */
s3_n2b_recover_result_t s3_n2b_select(
    const s3_n2b_slot_t slots[S3_N2B_SLOTS],
    uint64_t trusted_floor, uint64_t expected_epoch,
    s3_n2b_verify_fn verify, void *opaque,
    s3_n2b_recovered_t *out);

/* A mocked commit receipt never proves Flash/NVS durability. This gate
 * returns true only if both external readback and marker receipts are true.
 * Ambiguous receipts BLOCK; never call ACK or publish baseline. */
bool s3_n2b_commit_receipt(bool slot_authenticated_readback,
                           bool marker_durable_readback,
                           uint64_t next_generation,
                           uint64_t last_committed_generation);

#endif
