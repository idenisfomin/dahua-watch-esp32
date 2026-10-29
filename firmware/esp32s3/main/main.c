#include <stdio.h>

#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_system.h"

/*
 * Non-networked diagnostic application only.
 * No Wi-Fi credentials, Dahua commands, Telegram traffic, GPIO writes,
 * NVS operations, flash erases, or eFuse modifications.
 *
 * PSRAM integrity is covered by the ESP-IDF startup memtest enabled in
 * sdkconfig.defaults. This application only reports official PSRAM and heap
 * API results; it does not perform a separate pattern test yet.
 */
void app_main(void)
{
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);

    const size_t internal_total =
        heap_caps_get_total_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t internal_free =
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t internal_minimum_free =
        heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t internal_largest_free =
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t psram_minimum_free =
        heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
    const size_t psram_largest_free =
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);

    printf("\nDahua Guard S3: hardware smoke test (read-only)\n");
    printf("ESP-IDF: %s\n", esp_get_idf_version());
    printf("CPU cores: %d, chip revision: %d\n", chip.cores, chip.revision);
    printf("PSRAM initialized: %s\n", esp_psram_is_initialized() ? "yes" : "no");
    printf("PSRAM available by API: %zu bytes\n", esp_psram_get_size());
    printf("Internal 8-bit heap: %zu total / %zu free / %zu minimum / %zu largest bytes\n",
           internal_total, internal_free, internal_minimum_free, internal_largest_free);
    printf("Registered PSRAM heap: %zu total / %zu free / %zu minimum / %zu largest bytes\n",
           psram_total, psram_free, psram_minimum_free, psram_largest_free);
    printf("NOTE: ESP-IDF startup PSRAM memtest is enabled; no app pattern test yet.\n");
    printf("NOTE: No network, storage, security, or Dahua functions active.\n");
}
