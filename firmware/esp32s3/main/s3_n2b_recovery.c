#include "s3_n2b_recovery.h"
#include <limits.h>
#include <string.h>

s3_n2b_recover_result_t s3_n2b_select(
    const s3_n2b_slot_t slots[S3_N2B_SLOTS],
    uint64_t trusted_floor, uint64_t expected_epoch,
    s3_n2b_verify_fn verify, void *opaque,
    s3_n2b_recovered_t *out)
{
    if (out) memset(out, 0, sizeof(*out));
    if (!slots || !verify || !out || !expected_epoch ||
        trusted_floor == UINT64_MAX) return S3_N2B_RECOVER_BLOCKED;
    unsigned selected=0;
    uint64_t max_gen=0;
    unsigned committed=0;
    for (unsigned i=0;i<S3_N2B_SLOTS;i++) {
        const s3_n2b_slot_t *s=&slots[i];
        if (s->state == S3_N2B_EMPTY) {
            /* Empty records must be canonical zero, no hidden marker. */
            if (s->schema != 0 || s->epoch != 0 ||
                s->generation != 0 || s->checkpoint_id != 0)
                return S3_N2B_RECOVER_BLOCKED;
            for (unsigned k=0;k<S3_N2B_TAG_SIZE;k++)
                if (s->tag[k] != 0) return S3_N2B_RECOVER_BLOCKED;
            continue;
        }
        if (s->state != S3_N2B_PREPARED &&
            s->state != S3_N2B_COMMITTED) return S3_N2B_RECOVER_BLOCKED;
        if (s->schema != S3_N2B_SCHEMA ||
            s->epoch != expected_epoch ||
            !s->generation || s->generation == UINT64_MAX ||
            !s->checkpoint_id || !verify(s,i,opaque))
            return S3_N2B_RECOVER_BLOCKED;
        if (s->state != S3_N2B_COMMITTED) continue;
        if (committed && s->generation == max_gen)
            return S3_N2B_RECOVER_BLOCKED;
        committed++;
        if(s->generation > max_gen) {
            selected=i;
            max_gen=s->generation;
        }
    }
    if (!committed) {
        return trusted_floor == 0 ? S3_N2B_RECOVER_EMPTY
                                  : S3_N2B_RECOVER_BLOCKED;
    }
    if (max_gen < trusted_floor) return S3_N2B_RECOVER_BLOCKED;
    /* Two alternating slots normally contain consecutive committed
     * generations. Reject impossible gaps or duplicate generations. */
    if (committed == 2U) {
        const uint64_t older=slots[1U-selected].generation;
        if (older == UINT64_MAX || older+1U != max_gen)
            return S3_N2B_RECOVER_BLOCKED;
    }
    out->valid=true;
    out->selected_slot=selected;
    out->generation=max_gen;
    out->checkpoint_id=slots[selected].checkpoint_id;
    return S3_N2B_RECOVER_OK;
}

bool s3_n2b_commit_receipt(bool slot_authenticated_readback,
                           bool marker_durable_readback,
                           uint64_t next_generation,
                           uint64_t last_committed_generation)
{
    return slot_authenticated_readback && marker_durable_readback &&
           next_generation != 0 && next_generation != UINT64_MAX &&
           last_committed_generation != UINT64_MAX &&
           next_generation == last_committed_generation + 1U;
}
