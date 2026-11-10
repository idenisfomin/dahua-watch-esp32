#include "s3_tg_bootstrap_model.h"
#include "s3_telegram_delivery.h"

#include <string.h>

static void wipe(void *address,size_t length)
{
    volatile unsigned char *p=(volatile unsigned char *)address;
    while(length--) *p++=0U;
}
static bool ids_valid(const s3_tg_boot_record_t *record)
{
    return record && record->owner_user_id>0 &&
           record->owner_private_chat_id>0 &&
           record->owner_user_id<=S3_TG_BOOT_MAX_OWNER_ID &&
           record->owner_private_chat_id<=S3_TG_BOOT_MAX_OWNER_ID;
}
static bool token_valid(const s3_tg_boot_record_t *record)
{
    if (!record || !memchr(record->bot_token,0,sizeof(record->bot_token)))
        return false;
    return s3_tg_valid_token(record->bot_token);
}
static bool staging_valid(const s3_tg_boot_record_t *record,
                          uint64_t previous_generation)
{
    if (!ids_valid(record) || !token_valid(record) ||
        previous_generation==UINT64_MAX ||
        record->provisioning_generation<=previous_generation ||
        record->verified_initial_cursor==0U ||
        record->verified_initial_cursor>S3_TG_BOOT_MAX_CURSOR)
        return false;
    return true;
}
static bool constant_time_token_equal(const char *a,const char *b)
{
    unsigned char different=0U;
    for(size_t i=0;i<S3_TG_BOOT_TOKEN_CAP;++i)
        different|=(unsigned char)(a[i]^b[i]);
    return different==0U;
}
static bool same_record(const s3_tg_boot_record_t *a,
                        const s3_tg_boot_record_t *b)
{
    return a && b &&
           a->provisioning_generation==b->provisioning_generation &&
           a->owner_user_id==b->owner_user_id &&
           a->owner_private_chat_id==b->owner_private_chat_id &&
           a->verified_initial_cursor==b->verified_initial_cursor &&
           constant_time_token_equal(a->bot_token,b->bot_token);
}
void s3_tg_boot_model_init(s3_tg_boot_model_t *model)
{
    if(!model) return;
    memset(model,0,sizeof(*model));
    model->initialized=true;
    model->state=S3_TG_BOOT_DISARMED;
}
void s3_tg_boot_model_fault(s3_tg_boot_model_t *model)
{
    if (!model) return;
    wipe(&model->staged,sizeof(model->staged));
    model->state=S3_TG_BOOT_FAULT;
}
bool s3_tg_boot_model_stage(s3_tg_boot_model_t *model,
                            const s3_tg_boot_record_t *record,
                            uint64_t previous_generation,
                            bool simulated_physical_presence,
                            bool simulated_owner_authenticated)
{
    if (model && model->initialized && model->state==S3_TG_BOOT_STAGED) {
        /* A second configuration during a pending transaction is ambiguous. */
        s3_tg_boot_model_fault(model);
        return false;
    }
    if (!model || !model->initialized ||
        model->state!=S3_TG_BOOT_DISARMED ||
        !simulated_physical_presence ||
        !simulated_owner_authenticated ||
        !staging_valid(record,previous_generation))
        return false;
    memset(&model->staged,0,sizeof(model->staged));
    model->staged.provisioning_generation=record->provisioning_generation;
    model->staged.owner_user_id=record->owner_user_id;
    model->staged.owner_private_chat_id=record->owner_private_chat_id;
    model->staged.verified_initial_cursor=record->verified_initial_cursor;
    const size_t n=strlen(record->bot_token);
    memcpy(model->staged.bot_token,record->bot_token,n+1U);
    model->state=S3_TG_BOOT_STAGED;
    return true;
}
bool s3_tg_boot_model_commit(s3_tg_boot_model_t *model,
                              const s3_tg_boot_io_t *io)
{
    if (!model || !model->initialized ||
        model->state!=S3_TG_BOOT_STAGED)
        return false;
    if (!io || !io->write_credentials || !io->read_credentials ||
        !io->seed_cursor || !io->read_cursor) {
        s3_tg_boot_model_fault(model);
        return false;
    }

    s3_tg_boot_record_t readback={0};
    bool ok=io->write_credentials(io->context,&model->staged) &&
            io->read_credentials(io->context,&readback) &&
            same_record(&model->staged,&readback);
    wipe(&readback,sizeof(readback));
    if (!ok) {
        s3_tg_boot_model_fault(model);
        return false;
    }
    model->state=S3_TG_BOOT_CREDENTIALS_CONFIRMED;

    const s3_tg_boot_record_t *staged=&model->staged;
    const uint64_t generation=staged->provisioning_generation;
    const uint64_t first_cursor=staged->verified_initial_cursor;
    const int64_t owner=staged->owner_user_id;
    const int64_t chat=staged->owner_private_chat_id;
    if (!io->seed_cursor(io->context,generation,owner,chat,first_cursor)) {
        s3_tg_boot_model_fault(model);
        return false;
    }
    model->state=S3_TG_BOOT_CURSOR_CONFIRMED;

    uint64_t second_read=0U;
    if (!io->read_cursor(io->context,generation,owner,chat,
                         &second_read) ||
        second_read!=first_cursor) {
        s3_tg_boot_model_fault(model);
        return false;
    }
    model->committed_generation=generation;
    wipe(&model->staged,sizeof(model->staged));
    model->state=S3_TG_BOOT_HOST_READY;
    return true;
}
bool s3_tg_boot_production_admitted(void)
{
    return false;
}
