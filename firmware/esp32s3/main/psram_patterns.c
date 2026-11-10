#include "psram_patterns.h"

/*
 * The offset is relative to the start of the simultaneously tested allocation,
 * not a physical PSRAM address. The hash produces reproducible test data;
 * it is NOT a cryptographic random number generator.
 */
uint8_t psram_pattern_byte(psram_pattern_t pattern, size_t offset)
{
    const uint32_t index = (uint32_t)offset;

    switch (pattern) {
    case PSRAM_PATTERN_ZERO:
        return UINT8_C(0x00);
    case PSRAM_PATTERN_ONES:
        return UINT8_C(0xff);
    case PSRAM_PATTERN_AA:
        return UINT8_C(0xaa);
    case PSRAM_PATTERN_55:
        return UINT8_C(0x55);
    case PSRAM_PATTERN_ADDRESS:
        return (uint8_t)(index ^ (index >> 8) ^ (index >> 16) ^
                         (index >> 24) ^ UINT32_C(0x5a));
    case PSRAM_PATTERN_PSEUDORANDOM: {
        uint32_t x = index ^ PSRAM_PATTERN_SEED;
        x ^= x >> 16;
        x *= UINT32_C(0x7feb352d);
        x ^= x >> 15;
        x *= UINT32_C(0x846ca68b);
        x ^= x >> 16;
        return (uint8_t)x;
    }
    case PSRAM_PATTERN_COUNT:
    default:
        return UINT8_C(0x00);  /* Never used by the bounded test loop. */
    }
}

const char *psram_pattern_name(psram_pattern_t pattern)
{
    switch (pattern) {
    case PSRAM_PATTERN_ZERO:         return "00";
    case PSRAM_PATTERN_ONES:         return "ff";
    case PSRAM_PATTERN_AA:           return "aa";
    case PSRAM_PATTERN_55:           return "55";
    case PSRAM_PATTERN_ADDRESS:      return "address";
    case PSRAM_PATTERN_PSEUDORANDOM: return "seeded";
    case PSRAM_PATTERN_COUNT:
    default:                         return "invalid";
    }
}
