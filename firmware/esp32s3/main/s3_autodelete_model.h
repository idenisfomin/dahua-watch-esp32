#ifndef S3_AUTODELETE_MODEL_H
#define S3_AUTODELETE_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dahua_snapshot.h"

#define S3_AD_MAX_SIMULATED_INTENTS 2U

typedef enum {
    S3_AD_DISARMED = 0,
    S3_AD_OBSERVING,
    S3_AD_STAGED,
    S3_AD_READY_SIMULATION,
    S3_AD_AWAITING_REOBSERVATION,
    S3_AD_SUSPENDED
} s3_ad_state_t;

typedef enum {
    S3_AD_RESULT_DISARMED = 0,
    S3_AD_RESULT_NONE,
    S3_AD_RESULT_STAGED,
    S3_AD_RESULT_SIMULATION_READY,
    S3_AD_RESULT_ABSENT_NOT_ATTRIBUTED,
    S3_AD_RESULT_SUSPENDED
} s3_ad_result_t;

/*
 * HOST/COMPILE-ONLY POLICY MODEL. Not an account deletion implementation.
 * NO network, Flash, persistent secret, Dahua RPC or transport adapter.
 * These bounded model state structures must NOT be put on a FreeRTOS stack.
 * The existing Dahua RPC2 parser always returns validated_complete=0,
 * so real RPC2 responses cannot arm this model.
 */
typedef struct {
    users_snapshot_t approved_names; /* owner-approved allowlist, not learned */
    users_snapshot_t staged;
    char pending_name[DAHUA_MAX_NAME];
    uint64_t last_sequence;
    uint64_t next_token;
    uint64_t active_token;
    uint8_t simulated_intents;
    uint8_t max_intents;
    s3_ad_state_t state;
    bool initialized;
} s3_ad_model_t;

void s3_ad_model_init(s3_ad_model_t *ctx);

/*
 * owner_approved is a SIMULATED assumption, not verified provisioning.
 * approved must be an owner-validated complete snapshot, including admin.
 * max_intents must be 1..S3_AD_MAX_SIMULATED_INTENTS; it is an epoch
 * cap, NOT a durable daily quota.
 */
bool s3_ad_model_configure(s3_ad_model_t *ctx,
                           const users_snapshot_t *approved,
                           bool owner_approved,
                           uint8_t max_intents);

/* Increments are caller-provided; NOT an authentication/freshness proof.
 * Any malformed/unverified response makes the model permanently SUSPENDED.
 */
s3_ad_result_t s3_ad_model_observe(s3_ad_model_t *ctx,
                                   const users_snapshot_t *snapshot,
                                   uint64_t observation_sequence);

/*
 * Returns ONE simulated intent (name/token), then moves to AWAITING.
 * No function in this module can issue any real deletion.
 * On ambiguous network success/failure the controller must call fault()
 * rather than retrying. Later complete observation can establish absence,
 * but NEVER causality (that this controller performed deletion).
 */
bool s3_ad_model_claim_simulated_intent(
    s3_ad_model_t *ctx, char name[DAHUA_MAX_NAME], uint64_t *token);

void s3_ad_model_fault(s3_ad_model_t *ctx);

/* Explicit release gate: always false, even after simulated success. */
bool s3_ad_model_production_admitted(void);

#endif
