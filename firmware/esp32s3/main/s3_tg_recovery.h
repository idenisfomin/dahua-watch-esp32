#ifndef S3_TG_RECOVERY_H
#define S3_TG_RECOVERY_H
#include "s3_tg_bootstrap_model.h"
#include "s3_tg_secure_cursor.h"
#include <stdbool.h>
/* Protected storage primitives, single owner only. Not a safety/RPC controller.
 * caller must stop/drain real destructive work BEFORE persisting pause. */
esp_err_t s3_tg_pause_read(const s3_tg_cursor_binding_t *);
esp_err_t s3_tg_pause_save(const s3_tg_cursor_binding_t *);
typedef struct {
    s3_tg_boot_record_t owner;
    uint64_t cursor;
    bool stopped; /* true even on failure */
} s3_tg_recovered_t;
/* expected binding MUST originate in independently trusted provisioning.
 * No repair writes; no network admission; missing partial state blocks.
 * Plain token only published after all records validate. Caller wipes it. */
esp_err_t s3_tg_recover(const s3_tg_cursor_binding_t *,s3_tg_recovered_t *);
#endif
