#include "s3_n2b2_tx.h"
#include <limits.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i=0;i<4U;i++) p[i]=(uint8_t)(v>>(8U*i));
}
static void put64(uint8_t *p, uint64_t v)
{
    for (unsigned i=0;i<8U;i++) p[i]=(uint8_t)(v>>(8U*i));
}
static void commit_bytes(const uint8_t *record, size_t length, uint64_t gen,
                         uint8_t dest[S3_N2B2_COMMIT_BYTES])
{
    const size_t payload=length-S3_N2B2_HEAD-S3_N2B2_TAG;
    memcpy(dest,record+60U,S3_N2B2_NONCE);
    memcpy(dest+S3_N2B2_NONCE,record+S3_N2B2_HEAD+payload,S3_N2B2_TAG);
    put32(dest+28U,(uint32_t)payload);
    put64(dest+32U,gen);
}
static s3_n2b2_model_result_t block(s3_n2b2_model_t *m)
{
    if (m) {
        m->blocked=true;
        if (m->work) {
            s3_n2b2_wipe(&m->work->recovered,sizeof(m->work->recovered));
            s3_n2b2_wipe(&m->work->decoded,sizeof(m->work->decoded));
            s3_n2b2_wipe(m->work->plaintext,sizeof(m->work->plaintext));
        }
    }
    return S3_N2B2_MODEL_BLOCKED;
}
bool s3_n2b2_model_init(s3_n2b2_model_t *m,
                       const s3_n2b2_identity_t *i,
                       const s3_n2b2_crypto_t *c,
                       const s3_n2b2_store_port_t *s,
                       s3_n2b2_workspace_t *work, bool fresh)
{
    if (!m) return false;
    memset(m,0,sizeof(*m));
    if (!i || !i->verified_external_identity || !i->key_id ||
        !i->owner_epoch || !c || !c->seal || !c->open || !s ||
        !s->read || !s->write || !s->erase_marker ||
        !s->reserve_nonce ||
        !s->read_floor || !s->advance_floor || !work)
        return false;
    uint8_t device_nonzero=0, owner_nonzero=0;
    for (unsigned k=0;k<16U;k++) {
        device_nonzero|=i->device_id[k];
        owner_nonzero|=i->owner_id[k];
    }
    if (!device_nonzero || !owner_nonzero) return false;
    m->identity=i; m->crypto=c; m->store=s; m->work=work;
    m->test_fixture_fresh=fresh;
    return true;
}

/* Must validate *each* encountered record+marker, not just the highest
 * generation. A fake IO result is not physical durability or authenticity. */
s3_n2b2_model_result_t s3_n2b2_model_recover(
    s3_n2b2_model_t *m, s3_n2b2_position_t *position)
{
    if (position) memset(position,0,sizeof(*position));
    if (!m || !m->identity || !m->store || !m->crypto || !m->work ||
        !position || m->blocked) return block(m);
    s3_n2b2_workspace_t *const w=m->work;
    s3_n2b2_wipe(&w->recovered,sizeof(w->recovered));
    uint64_t floor=0;
    if (m->store->read_floor(m->store->ctx,&floor)!=S3_N2B2_IO_OK ||
        floor==UINT64_MAX) return block(m);

    unsigned committed=0, prepared=0;
    uint64_t greatest=0, other=0;
    unsigned chosen=0;
    for (unsigned slot=0;slot<2U;slot++) {
        size_t record_len=0;
        const s3_n2b2_io_t status=m->store->read(
            m->store->ctx,slot,S3_N2B2_CHECKPOINT,
            w->io_buffer,sizeof(w->io_buffer),&record_len);
        if (status==S3_N2B2_IO_MISSING) {
            if (record_len!=0) return block(m);
            size_t orphan_len=0;
            if (m->store->read(m->store->ctx,slot,S3_N2B2_MARKER,
                               w->marker,sizeof(w->marker),&orphan_len)
                !=S3_N2B2_IO_MISSING || orphan_len!=0)
                return block(m);
            continue;
        }
        if (status!=S3_N2B2_IO_OK ||
            record_len<S3_N2B2_HEAD+S3_N2B1_HEADER_BYTES+S3_N2B2_TAG ||
            record_len>sizeof(w->io_buffer)) return block(m);
        size_t payload_len=0;
        uint64_t gen=0;
        if (s3_n2b2_open(m->identity,m->crypto,slot,S3_N2B2_CHECKPOINT,
                         w->io_buffer,record_len,w->plaintext,
                         sizeof(w->plaintext),&payload_len,&gen)
            !=S3_N2B2_ENV_OK ||
            !s3_n2b1_decode(w->plaintext,payload_len,
                            m->identity->owner_epoch,gen,&w->decoded))
            return block(m);
        uint8_t commitment[S3_N2B2_COMMIT_BYTES];
        commit_bytes(w->io_buffer,record_len,gen,commitment);
        size_t marker_len=0;
        const s3_n2b2_io_t ms=m->store->read(
            m->store->ctx,slot,S3_N2B2_MARKER,
            w->marker,sizeof(w->marker),&marker_len);
        if (ms==S3_N2B2_IO_MISSING) {
            if (marker_len!=0) return block(m);
            prepared++;
            /* Old superseded record can temporarily be unmarked after
             * clearing an alternate marker. It cannot claim freshness. */
            if (gen>=floor && gen!=floor+1U)
                return block(m);
            continue;
        }
        if (ms!=S3_N2B2_IO_OK || marker_len>sizeof(w->marker))
            return block(m);
        size_t marked_len=0;
        uint64_t marked_gen=0;
        if (s3_n2b2_open(m->identity,m->crypto,slot,S3_N2B2_MARKER,
                         w->marker,marker_len,w->plaintext,
                         sizeof(w->plaintext),&marked_len,&marked_gen)
            !=S3_N2B2_ENV_OK ||
            marked_gen!=gen || marked_len!=sizeof(commitment) ||
            memcmp(w->plaintext,commitment,sizeof(commitment))!=0)
            return block(m);

        committed++;
        if (gen==greatest) return block(m);
        if (gen>greatest) {
            other=greatest;
            greatest=gen;
            chosen=slot;
            memcpy(&w->recovered,&w->decoded,sizeof(w->decoded));
        } else {
            other=gen;
        }
    }
    s3_n2b2_wipe(w->plaintext,sizeof(w->plaintext));
    s3_n2b2_wipe(&w->decoded,sizeof(w->decoded));

    if (committed==0U) {
        if (floor!=0U || prepared!=0U || !m->test_fixture_fresh)
            return block(m);
        return S3_N2B2_MODEL_EMPTY;
    }
    if (greatest!=floor ||
        (committed==2U && (other==UINT64_MAX || other+1U!=greatest)))
        return block(m);
    position->slot=chosen;
    position->generation=greatest;
    position->valid=true;
    return S3_N2B2_MODEL_RECOVERED;
}

/* Host-only commit transaction. Calls no Flash/SDK; fake IO and fake
 * counter may lie, so MODEL_COMMITTED cannot be used to authorize ACK. */
s3_n2b2_model_result_t s3_n2b2_model_commit(
    s3_n2b2_model_t *m, const s3_account_monitor_t *proposed,
    const s3_n2b2_position_t *current, s3_n2b2_position_t *next)
{
    if (next) memset(next,0,sizeof(*next));
    if (!m || !m->work || !proposed || !current || !next || m->blocked)
        return block(m);
    s3_n2b2_position_t actual={0};
    const s3_n2b2_model_result_t recovered=s3_n2b2_model_recover(m,&actual);
    if (recovered==S3_N2B2_MODEL_BLOCKED) return block(m);
    if (recovered==S3_N2B2_MODEL_EMPTY) {
        if (current->valid || current->generation!=0) return block(m);
    } else if (!current->valid || !actual.valid ||
               current->generation!=actual.generation ||
               current->slot!=actual.slot)
        return block(m);

    const uint64_t old_gen=actual.valid ? actual.generation : 0U;
    if (old_gen>=UINT64_MAX-1U) return block(m);
    const uint64_t gen=old_gen+1U;
    const unsigned target=actual.valid ? 1U-actual.slot : 0U;
    s3_n2b2_workspace_t *const w=m->work;
    /* Validate candidate without mutating storage. In particular, bad M1
     * input must not first erase the previous alternate marker. */
    size_t payload_len=0;
    if (!s3_n2b1_encode(proposed,m->identity->owner_epoch,gen,
                        w->plaintext,sizeof(w->plaintext),&payload_len))
        return block(m);
    /* Never overwrite a committed record while its old authenticated
     * marker remains: a crash could make a new PREPARED look corrupted.
     * The latest committed generation lives in the OTHER slot. */
    if (m->store->erase_marker(m->store->ctx,target)!=S3_N2B2_IO_OK)
        return block(m);
    size_t marker_absent_len=0;
    if (m->store->read(m->store->ctx,target,S3_N2B2_MARKER,
                       w->marker,sizeof(w->marker),&marker_absent_len)
        !=S3_N2B2_IO_MISSING || marker_absent_len!=0)
        return block(m);
    uint8_t record_nonce[S3_N2B2_NONCE]={0};
    if (m->store->reserve_nonce(m->store->ctx,record_nonce)
        !=S3_N2B2_IO_OK) return block(m);
    size_t record_len=0;
    if (s3_n2b2_seal(m->identity,m->crypto,target,S3_N2B2_CHECKPOINT,
                     gen,record_nonce,w->plaintext,payload_len,
                     w->record,sizeof(w->record),&record_len)
        !=S3_N2B2_ENV_OK) return block(m);
    s3_n2b2_wipe(w->plaintext,sizeof(w->plaintext));
    if (m->store->write(m->store->ctx,target,S3_N2B2_CHECKPOINT,
                        w->record,record_len)!=S3_N2B2_IO_OK)
        return block(m);

    size_t check_len=0;
    if (m->store->read(m->store->ctx,target,S3_N2B2_CHECKPOINT,
                       w->io_buffer,sizeof(w->io_buffer),&check_len)
        !=S3_N2B2_IO_OK ||
        check_len!=record_len ||
        memcmp(w->record,w->io_buffer,record_len)!=0)
        return block(m);
    size_t checked_plain=0;
    uint64_t checked_gen=0;
    if (s3_n2b2_open(m->identity,m->crypto,target,S3_N2B2_CHECKPOINT,
                     w->io_buffer,check_len,w->plaintext,
                     sizeof(w->plaintext),&checked_plain,&checked_gen)
        !=S3_N2B2_ENV_OK || checked_gen!=gen ||
        !s3_n2b1_decode(w->plaintext,checked_plain,m->identity->owner_epoch,
                        gen,&w->decoded))
        return block(m);
    s3_n2b2_wipe(w->plaintext,sizeof(w->plaintext));
    s3_n2b2_wipe(&w->decoded,sizeof(w->decoded));

    uint8_t marker_payload[S3_N2B2_COMMIT_BYTES];
    commit_bytes(w->record,record_len,gen,marker_payload);
    uint8_t marker_nonce[S3_N2B2_NONCE]={0};
    if (m->store->reserve_nonce(m->store->ctx,marker_nonce)
        !=S3_N2B2_IO_OK ||
        memcmp(marker_nonce,record_nonce,sizeof(marker_nonce))==0)
        return block(m);
    size_t marker_len=0;
    if (s3_n2b2_seal(m->identity,m->crypto,target,S3_N2B2_MARKER,gen,
                     marker_nonce,marker_payload,sizeof(marker_payload),
                     w->marker,sizeof(w->marker),&marker_len)
        !=S3_N2B2_ENV_OK) return block(m);
    if (m->store->write(m->store->ctx,target,S3_N2B2_MARKER,
                        w->marker,marker_len)!=S3_N2B2_IO_OK)
        return block(m);
    check_len=0;
    if (m->store->read(m->store->ctx,target,S3_N2B2_MARKER,
                       w->io_buffer,sizeof(w->io_buffer),&check_len)
        !=S3_N2B2_IO_OK ||
        check_len!=marker_len ||
        memcmp(w->marker,w->io_buffer,marker_len)!=0)
        return block(m);
    if (s3_n2b2_open(m->identity,m->crypto,target,S3_N2B2_MARKER,
                     w->io_buffer,check_len,w->plaintext,
                     sizeof(w->plaintext),&checked_plain,&checked_gen)
        !=S3_N2B2_ENV_OK || checked_gen!=gen ||
        checked_plain!=sizeof(marker_payload) ||
        memcmp(w->plaintext,marker_payload,sizeof(marker_payload))!=0)
        return block(m);
    s3_n2b2_wipe(w->plaintext,sizeof(w->plaintext));
    s3_n2b2_wipe(marker_payload,sizeof(marker_payload));
    if (m->store->advance_floor(m->store->ctx,old_gen,gen)
        !=S3_N2B2_IO_OK) return block(m);
    uint64_t after=0;
    if (m->store->read_floor(m->store->ctx,&after)!=S3_N2B2_IO_OK ||
        after!=gen) return block(m);
    next->valid=true; next->generation=gen; next->slot=target;
    return S3_N2B2_MODEL_COMMITTED;
}
bool s3_n2b2_model_production_admitted(const s3_n2b2_model_t *model)
{
    (void)model;
    return false;
}
