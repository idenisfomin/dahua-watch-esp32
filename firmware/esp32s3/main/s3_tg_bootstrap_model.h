#ifndef S3_TG_BOOTSTRAP_MODEL_H
#define S3_TG_BOOTSTRAP_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * HOST/COMPILE-ONLY owner provisioning TRANSACTION MODEL.
 * No physical proof, cryptographic owner verification, secure storage,
 * NVS writes, network, Telegram or Dahua operations in this module.
 * No callback can imply production admission; real owners must be
 * verified by an independent device-bound authenticated workflow.
 */
#define S3_TG_BOOT_TOKEN_CAP 128U
#define S3_TG_BOOT_MAX_CURSOR UINT64_C(9007199254740990)
#define S3_TG_BOOT_MAX_OWNER_ID INT64_C(4503599627370495)

typedef enum {
    S3_TG_BOOT_DISARMED = 0,
    S3_TG_BOOT_STAGED,
    S3_TG_BOOT_CREDENTIALS_CONFIRMED,
    S3_TG_BOOT_CURSOR_CONFIRMED,
    S3_TG_BOOT_HOST_READY,
    S3_TG_BOOT_FAULT
} s3_tg_boot_state_t;

typedef struct {
    uint64_t provisioning_generation;
    int64_t owner_user_id;
    int64_t owner_private_chat_id;
    uint64_t verified_initial_cursor; /* externally verified assumption */
    char bot_token[S3_TG_BOOT_TOKEN_CAP]; /* secret: never log */
} s3_tg_boot_record_t;

typedef struct {
    s3_tg_boot_record_t staged;
    uint64_t committed_generation; /* RAM only, not anti-rollback */
    s3_tg_boot_state_t state;
    bool initialized;
} s3_tg_boot_model_t;

/* All callbacks are injected. Host callbacks are fixtures, NOT proof that
 * production encryption, owner authentication, rollback, power-loss
 * semantics or crash consistency have been validated.
 */
typedef bool (*s3_tg_boot_write_credentials_fn)(
    void *context, const s3_tg_boot_record_t *record);
typedef bool (*s3_tg_boot_read_credentials_fn)(
    void *context, s3_tg_boot_record_t *out);
typedef bool (*s3_tg_boot_seed_cursor_fn)(
    void *context,uint64_t generation,int64_t owner_id,
    int64_t chat_id,uint64_t initial_cursor);
typedef bool (*s3_tg_boot_read_cursor_fn)(
    void *context,uint64_t generation,int64_t owner_id,
    int64_t chat_id,uint64_t *cursor);

typedef struct {
    void *context;
    s3_tg_boot_write_credentials_fn write_credentials;
    s3_tg_boot_read_credentials_fn read_credentials;
    s3_tg_boot_seed_cursor_fn seed_cursor;
    s3_tg_boot_read_cursor_fn read_cursor;
} s3_tg_boot_io_t;

void s3_tg_boot_model_init(s3_tg_boot_model_t *model);

/* simulated flags are NOT actual hardware/owner proofs; this
 * model cannot connect Telegram regardless of their values.
 * previous_generation MUST be from independently trusted storage.
 * Source record is caller-owned and must be independently wiped.
 */
bool s3_tg_boot_model_stage(s3_tg_boot_model_t *model,
    const s3_tg_boot_record_t *record,
    uint64_t previous_generation,
    bool simulated_physical_presence,
    bool simulated_owner_authenticated);

/* Two distinct commits are NOT a single atomic NVS transaction.
 * Any failure is sticky FAULT and wipes staging token; no auto-retry.
 * This function is for TEST MODELS only, with injected callbacks.
 */
bool s3_tg_boot_model_commit(s3_tg_boot_model_t *model,
                              const s3_tg_boot_io_t *io);

void s3_tg_boot_model_fault(s3_tg_boot_model_t *model);

/* Deliberately cannot be overridden by a host proof/callback. */
bool s3_tg_boot_production_admitted(void);

#endif
