#include "s3_n2b1_codec.h"

#include <limits.h>
#include <string.h>

_Static_assert(DAHUA_MAX_NAME == 32U, "wire name size changed");
_Static_assert(sizeof(((snapshot_user_t *)0)->group) == 48U,
               "wire group size changed");
_Static_assert(sizeof(((s3_account_alert_t *)0)->old_group) == 48U,
               "wire old_group size changed");
_Static_assert(sizeof(((s3_account_alert_t *)0)->new_group) == 48U,
               "wire new_group size changed");
_Static_assert(S3_N2B1_MAX_BYTES == 27816U, "wire maximum changed");

static bool length_in(const char *s, size_t cap, size_t *length)
{
    const char *end = memchr(s, 0, cap);
    if (!end) return false;
    *length = (size_t)(end - s);
    return true;
}

static bool valid_name(const char *s, size_t cap)
{
    size_t n = 0;
    if (!length_in(s, cap, &n) || n == 0) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' ||
              c == '.')) return false;
    }
    return true;
}

static bool valid_group(const char *s, size_t cap)
{
    size_t n = 0;
    if (!length_in(s, cap, &n)) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20U || c == 0x7fU) return false;
    }
    return true;
}

static unsigned char lower_ascii(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + ('a' - 'A')) : c;
}

static bool same_name(const char *a, const char *b)
{
    while (*a && *b) {
        if (lower_ascii((unsigned char)*a) !=
            lower_ascii((unsigned char)*b)) return false;
        ++a; ++b;
    }
    return *a == *b;
}

static bool valid_snapshot(const users_snapshot_t *s, bool complete)
{
    if (s->count > DAHUA_MAX_USERS) return false;
    if (complete) {
        if (!s->count || s->validated_complete != 1) return false;
    } else if (s->count != 0 || s->validated_complete != 0) {
        return false;
    }
    for (size_t i = 0; i < s->count; ++i) {
        if (!valid_name(s->users[i].name, sizeof(s->users[i].name)) ||
            !valid_group(s->users[i].group, sizeof(s->users[i].group)))
            return false;
        for (size_t j = 0; j < i; ++j) {
            if (same_name(s->users[i].name, s->users[j].name))
                return false;
        }
    }
    return true;
}

static bool valid_monitor(const s3_account_monitor_t *m)
{
    if (!m || !m->initialized || m->blocked || !m->next_token ||
        m->pending_count > S3_MONITOR_MAX_PENDING ||
        m->pending_head > m->pending_count) return false;
    if (!valid_snapshot(&m->baseline, m->approved)) return false;

    if (!m->approved) {
        return m->next_token == 1U && m->pending_count == 0 &&
               m->pending_head == 0 &&
               valid_snapshot(&m->candidate, false);
    }

    if (!m->pending_count)
        return m->pending_head == 0 &&
               valid_snapshot(&m->candidate, false);

    if (m->pending_head >= m->pending_count ||
        !valid_snapshot(&m->candidate, true)) return false;

    uint64_t prev = 0;
    for (size_t i = 0; i < m->pending_count; ++i) {
        const s3_account_alert_t *e = &m->pending[i];
        if (!e->token || e->token >= m->next_token ||
            (i && (prev == UINT64_MAX || e->token != prev + 1U)) ||
            (e->kind != S3_ALERT_ADDED &&
             e->kind != S3_ALERT_REMOVED &&
             e->kind != S3_ALERT_CHANGED) ||
            !valid_name(e->name, sizeof(e->name)) ||
            !valid_group(e->old_group, sizeof(e->old_group)) ||
            !valid_group(e->new_group, sizeof(e->new_group)))
            return false;
        if ((e->kind == S3_ALERT_ADDED && e->old_group[0]) ||
            (e->kind == S3_ALERT_REMOVED && e->new_group[0]))
            return false;
        prev = e->token;
    }
    return prev == m->next_token - 1U;
}

static void put_u16(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
}

static void put_u64(uint8_t *dst, uint64_t value)
{
    for (size_t i = 0; i < 8; ++i)
        dst[i] = (uint8_t)(value >> (8U * i));
}

static uint16_t get_u16(const uint8_t *src)
{
    return (uint16_t)((uint16_t)src[0] | (uint16_t)src[1] << 8);
}

static uint64_t get_u64(const uint8_t *src)
{
    uint64_t n = 0;
    for (size_t i = 0; i < 8; ++i)
        n |= (uint64_t)src[i] << (8U * i);
    return n;
}

/* Never serialize slack bytes following NUL, even if memory is poisoned. */
static void encode_string(uint8_t *dst, const char *src, size_t cap)
{
    const size_t n = strlen(src);
    memset(dst, 0, cap);
    memcpy(dst, src, n);
}

static bool decode_string(char *dst, const uint8_t *src, size_t cap)
{
    const uint8_t *nul = memchr(src, 0, cap);
    if (!nul) return false;
    for (size_t i = (size_t)(nul - src) + 1U; i < cap; ++i)
        if (src[i] != 0) return false;
    memcpy(dst, src, cap);
    return true;
}

bool s3_n2b1_encode(const s3_account_monitor_t *m,
                    uint64_t owner_epoch, uint64_t generation,
                    uint8_t *dst, size_t capacity, size_t *written)
{
    if (written) *written = 0;
    if (!m || !dst || !written || !owner_epoch ||
        !generation || generation == UINT64_MAX || !valid_monitor(m))
        return false;

    const size_t needed = S3_N2B1_HEADER_BYTES +
        (m->baseline.count + m->candidate.count) * S3_N2B1_USER_BYTES +
        m->pending_count * S3_N2B1_ALERT_BYTES;
    if (needed > S3_N2B1_MAX_BYTES || capacity < needed) return false;

    memcpy(dst, "DGCP", 4U);
    dst[4] = 1U;
    dst[5] = m->approved ? 1U : 0U;
    put_u16(dst + 6U, 0U);
    put_u64(dst + 8U, owner_epoch);
    put_u64(dst + 16U, generation);
    put_u64(dst + 24U, m->next_token);
    put_u16(dst + 32U, (uint16_t)m->baseline.count);
    put_u16(dst + 34U, (uint16_t)m->candidate.count);
    put_u16(dst + 36U, (uint16_t)m->pending_count);
    put_u16(dst + 38U, (uint16_t)m->pending_head);

    size_t pos = S3_N2B1_HEADER_BYTES;
    for (unsigned s = 0; s < 2U; ++s) {
        const users_snapshot_t *snap = s ? &m->candidate : &m->baseline;
        for (size_t i = 0; i < snap->count; ++i) {
            encode_string(dst + pos, snap->users[i].name, DAHUA_MAX_NAME);
            pos += DAHUA_MAX_NAME;
            encode_string(dst + pos, snap->users[i].group, 48U);
            pos += 48U;
        }
    }
    for (size_t i = 0; i < m->pending_count; ++i) {
        const s3_account_alert_t *e = &m->pending[i];
        put_u64(dst + pos, e->token); pos += 8U;
        dst[pos++] = (uint8_t)e->kind;
        encode_string(dst + pos, e->name, DAHUA_MAX_NAME);
        pos += DAHUA_MAX_NAME;
        encode_string(dst + pos, e->old_group, 48U); pos += 48U;
        encode_string(dst + pos, e->new_group, 48U); pos += 48U;
    }
    if (pos != needed) return false; /* unreachable with verified shape */
    *written = needed;
    return true;
}

bool s3_n2b1_decode(const uint8_t *src, size_t length,
                    uint64_t expected_epoch, uint64_t expected_generation,
                    s3_account_monitor_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!src || length < S3_N2B1_HEADER_BYTES ||
        length > S3_N2B1_MAX_BYTES ||
        !expected_epoch || !expected_generation ||
        expected_generation == UINT64_MAX ||
        memcmp(src, "DGCP", 4U) || src[4] != 1U ||
        (src[5] & ~1U) || get_u16(src + 6U) != 0 ||
        get_u64(src + 8U) != expected_epoch ||
        get_u64(src + 16U) != expected_generation) return false;

    const size_t base = get_u16(src + 32U);
    const size_t candidate = get_u16(src + 34U);
    const size_t pending = get_u16(src + 36U);
    const size_t head = get_u16(src + 38U);
    if (base > DAHUA_MAX_USERS || candidate > DAHUA_MAX_USERS ||
        pending > S3_MONITOR_MAX_PENDING || head > pending) return false;
    const size_t expected = S3_N2B1_HEADER_BYTES +
        (base + candidate) * S3_N2B1_USER_BYTES +
        pending * S3_N2B1_ALERT_BYTES;
    if (length != expected) return false;

    out->initialized = true;
    out->approved = src[5] != 0;
    out->next_token = get_u64(src + 24U);
    out->baseline.count = base;
    out->baseline.validated_complete = base != 0 ? 1 : 0;
    out->candidate.count = candidate;
    out->candidate.validated_complete = candidate != 0 ? 1 : 0;
    out->pending_count = pending;
    out->pending_head = head;
    size_t pos = S3_N2B1_HEADER_BYTES;
    for (unsigned s = 0; s < 2U; ++s) {
        users_snapshot_t *snap = s ? &out->candidate : &out->baseline;
        for (size_t i = 0; i < snap->count; ++i) {
            if (!decode_string(snap->users[i].name,
                               src + pos, DAHUA_MAX_NAME)) goto reject;
            pos += DAHUA_MAX_NAME;
            if (!decode_string(snap->users[i].group, src + pos, 48U))
                goto reject;
            pos += 48U;
        }
    }
    for (size_t i = 0; i < pending; ++i) {
        s3_account_alert_t *e = &out->pending[i];
        e->token = get_u64(src + pos); pos += 8U;
        e->kind = (s3_alert_kind_t)src[pos++];
        if (!decode_string(e->name, src + pos, DAHUA_MAX_NAME))
            goto reject;
        pos += DAHUA_MAX_NAME;
        if (!decode_string(e->old_group, src + pos, 48U)) goto reject;
        pos += 48U;
        if (!decode_string(e->new_group, src + pos, 48U)) goto reject;
        pos += 48U;
    }
    if (pos == length && valid_monitor(out)) return true;
reject:
    memset(out, 0, sizeof(*out));
    return false;
}
