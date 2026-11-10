#pragma once
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_PARTITION_SUBTYPE_DATA_NVS 2
typedef struct {unsigned fake;} esp_partition_t;
const esp_partition_t *esp_partition_find_first(int type,int subtype,
                                                const char *label);
