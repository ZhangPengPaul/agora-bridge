#pragma once
#include <stddef.h>
typedef int esp_err_t;
typedef int nvs_handle_t;
enum {ESP_OK, ESP_ERR_NVS_NOT_FOUND, ESP_ERR_INVALID_SIZE, TEST_ERROR};
enum {NVS_READONLY, NVS_READWRITE};
esp_err_t nvs_flash_init(void);
esp_err_t nvs_flash_init_partition(const char *name);
esp_err_t nvs_open_from_partition(const char *part, const char *ns, int mode, nvs_handle_t *handle);
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *out, size_t *size);
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *in, size_t size);
esp_err_t nvs_commit(nvs_handle_t handle);
void nvs_close(nvs_handle_t handle);
