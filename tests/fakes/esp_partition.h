#pragma once
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_PARTITION_SUBTYPE_DATA_NVS 2
const void *esp_partition_find_first(int type, int subtype, const char *label);
