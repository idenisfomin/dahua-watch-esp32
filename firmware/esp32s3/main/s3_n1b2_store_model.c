#include "s3_n1b2_store_model.h"

#include <stddef.h>
#include <string.h>

s3_n1b2_model_result_t s3_n1b2_model_preflight(
    const s3_n1b2_model_inputs_t *input, bool for_new_nonce)
{
    if (input == NULL) return S3_N1B2_DENY_INVALID;
    if (s3_n1b_evaluate(&input->posture) != S3_N1B_ALLOW_MODEL_ONLY)
        return S3_N1B2_DENY_POSTURE;

    const size_t label_len = sizeof(S3_N1B2_PARTITION_LABEL);
    if (label_len > sizeof(input->partition_label) ||
        memcmp(input->partition_label, S3_N1B2_PARTITION_LABEL, label_len) != 0 ||
        !input->nvs_subtype_verified ||
        input->required_partition_size == 0 ||
        input->partition_size < input->required_partition_size)
        return S3_N1B2_DENY_PARTITION;

    if (!input->key_purpose_verified) return S3_N1B2_DENY_KEY;
    if (!input->device_binding_verified || !input->owner_binding_verified)
        return S3_N1B2_DENY_BINDING;
    if (for_new_nonce && !input->entropy_verified)
        return S3_N1B2_DENY_ENTROPY;
    return S3_N1B2_MODEL_ONLY;
}

void s3_n1b2_model_reset(s3_n1b2_store_model_t *store)
{
    if (store != NULL) {
        store->state = S3_N1B2_MODEL_CLOSED;
        store->last_result = S3_N1B2_DENY_INVALID;
    }
}

static s3_n1b2_model_result_t fail(s3_n1b2_store_model_t *store,
                                  s3_n1b2_model_result_t result)
{
    store->state = S3_N1B2_MODEL_BLOCKED;
    store->last_result = result;
    return result;
}

s3_n1b2_model_result_t s3_n1b2_model_open(
    s3_n1b2_store_model_t *store, const s3_n1b2_model_inputs_t *input,
    const s3_n1b2_model_ops_t *ops)
{
    if (store == NULL) return S3_N1B2_DENY_INVALID;
    if (store->state != S3_N1B2_MODEL_CLOSED)
        return S3_N1B2_DENY_STATE; /* sticky BLOCKED */
    s3_n1b2_model_result_t gate = s3_n1b2_model_preflight(input, false);
    if (gate != S3_N1B2_MODEL_ONLY) {
        store->last_result = gate;
        return gate; /* no provider side effects */
    }
    if (ops == NULL || ops->register_existing == NULL ||
        ops->read_security_cfg == NULL || ops->init_secure_partition == NULL ||
        ops->deregister == NULL)
        return fail(store, S3_N1B2_DENY_INVALID);

    bool acquired = false;
    const s3_n1b2_model_io_t reg = ops->register_existing(ops->ctx, &acquired);
    const bool reg_invalid =
        reg != S3_N1B2_IO_OK && reg != S3_N1B2_IO_FAILED &&
        reg != S3_N1B2_IO_AMBIGUOUS;

    s3_n1b2_model_io_t read = S3_N1B2_IO_FAILED;
    s3_n1b2_model_io_t init = S3_N1B2_IO_FAILED;
    if (reg == S3_N1B2_IO_OK && acquired) {
        read = ops->read_security_cfg(ops->ctx);
        if (read == S3_N1B2_IO_OK)
            init = ops->init_secure_partition(ops->ctx);
    }

    /* If registration partially acquired a handle, always attempt cleanup.
     * An OK return without an acquired handle is not proof of registration. */
    s3_n1b2_model_io_t cleanup = S3_N1B2_IO_OK;
    if (acquired) cleanup = ops->deregister(ops->ctx);
    if (cleanup != S3_N1B2_IO_OK)
        return fail(store, S3_N1B2_BLOCKED_CLEANUP);

    if (reg_invalid ||
        reg == S3_N1B2_IO_AMBIGUOUS ||
        read == S3_N1B2_IO_AMBIGUOUS ||
        init == S3_N1B2_IO_AMBIGUOUS ||
        (read != S3_N1B2_IO_OK && read != S3_N1B2_IO_FAILED) ||
        (init != S3_N1B2_IO_OK && init != S3_N1B2_IO_FAILED) ||
        (reg == S3_N1B2_IO_OK && !acquired))
        return fail(store, S3_N1B2_BLOCKED_AMBIGUOUS);

    if (reg != S3_N1B2_IO_OK || read != S3_N1B2_IO_OK ||
        init != S3_N1B2_IO_OK)
        return fail(store, S3_N1B2_BLOCKED_IO);

    store->state = S3_N1B2_MODEL_OPEN_FAKE;
    store->last_result = S3_N1B2_MODEL_ONLY;
    return S3_N1B2_MODEL_ONLY;
}

s3_n1b2_model_result_t s3_n1b2_model_close(s3_n1b2_store_model_t *store)
{
    if (store == NULL) return S3_N1B2_DENY_INVALID;
    if (store->state != S3_N1B2_MODEL_OPEN_FAKE)
        return S3_N1B2_DENY_STATE;
    store->state = S3_N1B2_MODEL_CLOSED;
    store->last_result = S3_N1B2_MODEL_ONLY;
    return S3_N1B2_MODEL_ONLY;
}

bool s3_n1b2_model_production_admitted(const s3_n1b2_store_model_t *store)
{
    (void)store;
    return false;
}
