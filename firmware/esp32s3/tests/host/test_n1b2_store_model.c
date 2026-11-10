#include "s3_n1b2_store_model.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    s3_n1b2_model_io_t reg, read, init, close;
    bool acquired;
    unsigned reg_calls, read_calls, init_calls, close_calls;
} fake_t;

static s3_n1b2_model_inputs_t good_input(void)
{
    s3_n1b2_model_inputs_t x = {0};
    x.posture.secure_boot = S3_N1B_YES;
    x.posture.flash_encryption = S3_N1B_YES;
    x.posture.flash_release_mode = S3_N1B_YES;
    x.posture.nvs_encryption = S3_N1B_YES;
    x.posture.protected_key_source = S3_N1B_YES;
    x.posture.authenticated_owner = S3_N1B_YES;
    x.posture.verified_secure_readback = S3_N1B_YES;
    memcpy(x.partition_label, S3_N1B2_PARTITION_LABEL,
           sizeof(S3_N1B2_PARTITION_LABEL));
    x.partition_size = 131072;
    x.required_partition_size = 65536;
    x.nvs_subtype_verified = true;
    x.key_purpose_verified = true;
    x.device_binding_verified = true;
    x.owner_binding_verified = true;
    x.entropy_verified = true;
    return x;
}

static fake_t default_fake(void)
{
    fake_t f = {0};
    f.acquired = true;
    return f;
}

static s3_n1b2_model_io_t fake_register(void *ctx, bool *acquired)
{
    fake_t *f = (fake_t *)ctx;
    ++f->reg_calls;
    *acquired = f->acquired;
    return f->reg;
}
static s3_n1b2_model_io_t fake_read(void *ctx)
{
    fake_t *f = (fake_t *)ctx;
    ++f->read_calls;
    return f->read;
}
static s3_n1b2_model_io_t fake_init(void *ctx)
{
    fake_t *f = (fake_t *)ctx;
    ++f->init_calls;
    return f->init;
}
static s3_n1b2_model_io_t fake_close(void *ctx)
{
    fake_t *f = (fake_t *)ctx;
    ++f->close_calls;
    return f->close;
}
static s3_n1b2_model_ops_t operations(fake_t *f)
{
    s3_n1b2_model_ops_t ops = {
        fake_register, fake_read, fake_init, fake_close, f
    };
    return ops;
}

static void preflight_matrix(void)
{
    s3_n1b2_model_inputs_t x = good_input();
    assert(s3_n1b2_model_preflight(NULL, false) == S3_N1B2_DENY_INVALID);
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_MODEL_ONLY);
    assert(s3_n1b2_model_preflight(&x, true) == S3_N1B2_MODEL_ONLY);

    /* N1-01/02: Kconfig flags and absent hardware proof fail closed. */
    x.posture.secure_boot = S3_N1B_NO;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_POSTURE);
    x.posture = good_input().posture;
    x.posture.protected_key_source = S3_N1B_UNKNOWN;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_POSTURE);
    x.posture = good_input().posture;

    /* N1-03/04: dedicated partition + exact label, subtype, size. */
    x.partition_label[0] = 'x';
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_PARTITION);
    x = good_input();
    x.partition_size = 4096;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_PARTITION);
    x = good_input();
    x.required_partition_size = 0;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_PARTITION);
    x = good_input();
    x.nvs_subtype_verified = false;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_PARTITION);

    /* N1-05/10/11/16: key/identity/entropy are independent prerequisites. */
    x = good_input();
    x.key_purpose_verified = false;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_KEY);
    x = good_input();
    x.device_binding_verified = false;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_BINDING);
    x = good_input();
    x.owner_binding_verified = false;
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_DENY_BINDING);
    x = good_input();
    x.entropy_verified = false;
    assert(s3_n1b2_model_preflight(&x, true) == S3_N1B2_DENY_ENTROPY);
    assert(s3_n1b2_model_preflight(&x, false) == S3_N1B2_MODEL_ONLY);

    /* Corruption of individual security fields is never considered verified. */
    for (unsigned i = 0; i < 10000; ++i) {
        x = good_input();
        switch (i % 8U) {
            case 0: x.posture.nvs_encryption = (s3_n1b_evidence_value_t)2; break;
            case 1: x.partition_label[0] = 0; break;
            case 2: x.partition_size = 0; break;
            case 3: x.key_purpose_verified = false; break;
            case 4: x.device_binding_verified = false; break;
            case 5: x.owner_binding_verified = false; break;
            case 6: x.nvs_subtype_verified = false; break;
            default: x.entropy_verified = false; break;
        }
        assert(s3_n1b2_model_preflight(&x, true) != S3_N1B2_MODEL_ONLY);
    }
    puts("N1B2_PREFLIGHT_MODEL_PASS 10000 corruptions");
}

static void lifecycle_matrix(void)
{
    const s3_n1b2_model_inputs_t x = good_input();
    const struct {
        s3_n1b2_model_io_t reg, read, init, close;
        bool acquired;
        s3_n1b2_model_result_t expected;
        unsigned calls[4];
    } cases[] = {
        {S3_N1B2_IO_FAILED,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,false,
         S3_N1B2_BLOCKED_IO,{1,0,0,0}},
        {S3_N1B2_IO_FAILED,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,true,
         S3_N1B2_BLOCKED_IO,{1,0,0,1}},
        {(s3_n1b2_model_io_t)97,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,true,
         S3_N1B2_BLOCKED_AMBIGUOUS,{1,0,0,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,false,
         S3_N1B2_BLOCKED_AMBIGUOUS,{1,0,0,0}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_FAILED,S3_N1B2_IO_OK,S3_N1B2_IO_OK,true,
         S3_N1B2_BLOCKED_IO,{1,1,0,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_AMBIGUOUS,S3_N1B2_IO_OK,S3_N1B2_IO_OK,true,
         S3_N1B2_BLOCKED_AMBIGUOUS,{1,1,0,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_FAILED,S3_N1B2_IO_OK,true,
         S3_N1B2_BLOCKED_IO,{1,1,1,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_AMBIGUOUS,S3_N1B2_IO_OK,true,
         S3_N1B2_BLOCKED_AMBIGUOUS,{1,1,1,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_FAILED,true,
         S3_N1B2_BLOCKED_CLEANUP,{1,1,1,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_AMBIGUOUS,true,
         S3_N1B2_BLOCKED_CLEANUP,{1,1,1,1}},
        {S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,S3_N1B2_IO_OK,true,
         S3_N1B2_MODEL_ONLY,{1,1,1,1}},
    };
    for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        fake_t f = default_fake();
        f.reg = cases[i].reg;
        f.read = cases[i].read;
        f.init = cases[i].init;
        f.close = cases[i].close;
        f.acquired = cases[i].acquired;
        s3_n1b2_model_ops_t ops = operations(&f);
        s3_n1b2_store_model_t store;
        s3_n1b2_model_reset(&store);
        assert(s3_n1b2_model_open(&store,&x,&ops) == cases[i].expected);
        assert(f.reg_calls == cases[i].calls[0]);
        assert(f.read_calls == cases[i].calls[1]);
        assert(f.init_calls == cases[i].calls[2]);
        assert(f.close_calls == cases[i].calls[3]);
        assert(!s3_n1b2_model_production_admitted(&store)); /* N1-18 */
        if (cases[i].expected == S3_N1B2_MODEL_ONLY) {
            assert(store.state == S3_N1B2_MODEL_OPEN_FAKE);
            assert(s3_n1b2_model_open(&store,&x,&ops) == S3_N1B2_DENY_STATE);
            assert(s3_n1b2_model_close(&store) == S3_N1B2_MODEL_ONLY);
            assert(s3_n1b2_model_open(&store,&x,&ops) == S3_N1B2_MODEL_ONLY);
            assert(s3_n1b2_model_close(&store) == S3_N1B2_MODEL_ONLY);
        } else {
            assert(store.state == S3_N1B2_MODEL_BLOCKED);
            assert(s3_n1b2_model_open(&store,&x,&ops) == S3_N1B2_DENY_STATE);
            assert(s3_n1b2_model_close(&store) == S3_N1B2_DENY_STATE);
        }
    }
    /* Preflight DENY and missing callback never invoke provider. */
    fake_t f = default_fake();
    s3_n1b2_model_ops_t ops = operations(&f);
    s3_n1b2_store_model_t store;
    s3_n1b2_model_reset(&store);
    s3_n1b2_model_inputs_t bad = good_input();
    bad.posture.nvs_encryption = S3_N1B_NO;
    assert(s3_n1b2_model_open(&store,&bad,&ops) == S3_N1B2_DENY_POSTURE);
    assert(f.reg_calls == 0);
    assert(store.state == S3_N1B2_MODEL_CLOSED);
    ops.deregister = NULL;
    assert(s3_n1b2_model_open(&store,&x,&ops) == S3_N1B2_DENY_INVALID);
    assert(store.state == S3_N1B2_MODEL_BLOCKED);
    assert(f.reg_calls == 0);
    assert(!s3_n1b2_model_production_admitted(NULL));
    puts("N1B2_LIFECYCLE_MODEL_PASS 11 failure variants, sticky BLOCKED");
}

int main(void)
{
    preflight_matrix();
    lifecycle_matrix();
    return 0;
}
