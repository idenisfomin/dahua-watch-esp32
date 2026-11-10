#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "psram_patterns.h"

/* Golden vectors calculated independently from the documented 32-bit hash. */
int main(void)
{
    const size_t offsets[] = {
        0x000000U, 0x000001U, 0x0000ffU, 0x000100U, 0x00ffffU,
        0x010000U, 0x100000U, 0x700000U, 0x7fffffU
    };
    const uint8_t expected_address[] = {
        0x5a, 0x5b, 0xa5, 0x5b, 0x5a, 0x5b, 0x4a, 0x2a, 0x25
    };
    const uint8_t expected_seeded[] = {
        0x5e, 0xb0, 0x10, 0x96, 0x27, 0x1d, 0x74, 0xaa, 0x62
    };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        assert(psram_pattern_byte(PSRAM_PATTERN_ZERO, offsets[i]) == 0x00);
        assert(psram_pattern_byte(PSRAM_PATTERN_ONES, offsets[i]) == 0xff);
        assert(psram_pattern_byte(PSRAM_PATTERN_AA, offsets[i]) == 0xaa);
        assert(psram_pattern_byte(PSRAM_PATTERN_55, offsets[i]) == 0x55);
        assert(psram_pattern_byte(PSRAM_PATTERN_ADDRESS, offsets[i]) == expected_address[i]);
        assert(psram_pattern_byte(PSRAM_PATTERN_PSEUDORANDOM, offsets[i]) == expected_seeded[i]);
    }
    for (int i = 0; i < (int)PSRAM_PATTERN_COUNT; ++i) {
        assert(psram_pattern_name((psram_pattern_t)i)[0] != '\0');
    }
    assert(PSRAM_PATTERN_SEED == UINT32_C(0xA5C3F17D));
    printf("HOST_PATTERN_VECTORS_PASS count=%zu patterns=%d\n",
           sizeof(offsets) / sizeof(offsets[0]), (int)PSRAM_PATTERN_COUNT);
    return 0;
}
