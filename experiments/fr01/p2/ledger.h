#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define P2_RECORD_BYTES 32U
#define P2_COOLDOWN_MS UINT64_C(1800000)
#define P2_ACK_MS UINT64_C(2000)
typedef struct { uint64_t sequence; uint32_t failures; } p2_record;
typedef enum { P2_FAULT=0, P2_COOLDOWN, P2_PERSISTING, P2_ISSUED } p2_phase;
typedef enum { P2_NOTHING=0, P2_STORE, P2_PERMIT } p2_action;
typedef struct {
    bool initialized;
    p2_phase phase;
    p2_record record;
    uint64_t last, due;
    uint8_t pending[P2_RECORD_BYTES];
} p2_retry;
/* No secrets; CRC detects corruption, not malicious modification or replay. */
void p2_encode(p2_record, uint8_t out[P2_RECORD_BYTES]);
bool p2_decode(const uint8_t *, size_t, p2_record *);
/* Host journal contract; this is NOT the internal NVS two-version layout. */
bool p2_load(const uint8_t a[P2_RECORD_BYTES], const uint8_t b[P2_RECORD_BYTES], p2_record *);
/* One zero-initialized owner object per actual boot. No hardware operations.
 * Caller must not simulate a reboot by creating another instance at runtime. */
void p2_retry_init(p2_retry *, const p2_record *, uint64_t now, uint32_t jitter);
p2_action p2_retry_poll(p2_retry *, uint64_t now);
/* Backend success means set + commit + readback succeeded. Ambiguous error false. */
p2_action p2_retry_ack(p2_retry *, bool backend_ok, const uint8_t *, size_t, uint64_t now);
