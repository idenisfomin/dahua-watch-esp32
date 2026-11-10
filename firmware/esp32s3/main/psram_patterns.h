#pragma once

#include <stddef.h>
#include <stdint.h>

typedef enum {
    PSRAM_PATTERN_ZERO = 0,
    PSRAM_PATTERN_ONES,
    PSRAM_PATTERN_AA,
    PSRAM_PATTERN_55,
    PSRAM_PATTERN_ADDRESS,
    PSRAM_PATTERN_PSEUDORANDOM,
    PSRAM_PATTERN_COUNT
} psram_pattern_t;

/* Fixed seed; do not use for cryptography or security decisions. */
#define PSRAM_PATTERN_SEED UINT32_C(0xA5C3F17D)

/* Pure function: the same offset/seed gives the same expected byte. */
uint8_t psram_pattern_byte(psram_pattern_t pattern, size_t offset);
const char *psram_pattern_name(psram_pattern_t pattern);
