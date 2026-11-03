#ifndef S3_N2B1_CODEC_H
#define S3_N2B1_CODEC_H

#include "s3_account_monitor.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Stable V1 wire format. Caller allocates buffers statically; no heap/SDK.
 * WARNING: encoding is NOT encryption, authentication, durability, or MAC.
 * Only feed decoded scratch to N2A after separately authenticated storage
 * recovery and a trusted epoch/generation check (N2B0 model is not that).
 */
#define S3_N2B1_HEADER_BYTES 40U
#define S3_N2B1_USER_BYTES 80U
#define S3_N2B1_ALERT_BYTES 137U
#define S3_N2B1_MAX_BYTES (S3_N2B1_HEADER_BYTES + \
    2U * DAHUA_MAX_USERS * S3_N2B1_USER_BYTES + \
    S3_MONITOR_MAX_PENDING * S3_N2B1_ALERT_BYTES)

/* This codec excludes M2B retry/claim state. It must not enable production. */
bool s3_n2b1_encode(const s3_account_monitor_t *monitor,
                    uint64_t owner_epoch, uint64_t generation,
                    uint8_t *dst, size_t capacity, size_t *written);

/* Decoding to a scratch object only. On failure out is zeroed.
 * expected_* are caller-supplied inputs, NOT cryptographic proof.
 * Source must not overlap destination. No trusted state is published here.
 */
bool s3_n2b1_decode(const uint8_t *source, size_t length,
                    uint64_t expected_epoch, uint64_t expected_generation,
                    s3_account_monitor_t *out);

#endif
