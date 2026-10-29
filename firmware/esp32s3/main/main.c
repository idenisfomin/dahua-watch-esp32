#include <stdio.h>

#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_system.h"

/*
 * Non-networked diagnostic application only.
 * No Wi-Fi credentials, Dahua commands, Telegram traffic, GPIO writes,
 * NVS operations, flash erases, or eFuse modifications.
 *
 * This application does not validate PSRAM integrity. Any PSRAM reported
 * below is only the heap memory currently registered by ESP-IDF.
 */
void app_main(void)
{
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);

    const size_t internal_total =
        heap_caps_get_total_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t internal_free =
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);

    printf("\nDahua Guard S3: hardware smoke test (read-only)\n");
    printf("ESP-IDF: %s\n", esp_get_idf_version());
    printf("CPU cores: %d, chip revision: %d\n", chip.cores, chip.revision);
    printf("Internal 8-bit heap: %zu total / %zu free bytes\n",
           internal_total, internal_free);
    printf("Registered PSRAM heap: %zu total / %zu free bytes\n",
           psram_total, psram_free);
    printf("NOTE: PSRAM heap size is not a memory integrity test.\n");
    printf("NOTE: No network, storage, security, or Dahua functions active.\n");
}
