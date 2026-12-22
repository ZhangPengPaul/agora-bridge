#include "wifi_store.h"
#include "../panel.h"
#include "esp_partition.h"
#include "nvs_flash.h"

static const char *partition;
static const char *const ns = "agora_bridge";

bool wifi_store_init(void) {
    // Never erase an NVS partition to fix an init error; other applications
    // may have data there. A damaged dedicated partition is not a fallback.
    bool dedicated = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                            ESP_PARTITION_SUBTYPE_DATA_NVS, "bridge_cfg") != NULL;
    const char *label = dedicated ? "bridge_cfg" : "nvs";
    esp_err_t result = dedicated ? nvs_flash_init_partition(label) : nvs_flash_init();
    partition = result == ESP_OK ? label : NULL;
    return partition != NULL;
}

static esp_err_t read_key(const char *space, Profile *out) {
    nvs_handle_t h;
    esp_err_t rc = nvs_open_from_partition(partition, space, NVS_READONLY, &h);
    if (rc != ESP_OK) return rc;
    size_t n = sizeof(*out);
    rc = nvs_get_blob(h, "profile", out, &n);
    nvs_close(h);
    if (rc != ESP_OK) return rc;
    return valid_profile(out, n) ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

bool wifi_store_load(Profile *out) {
    memset(out, 0, sizeof(*out));
    if (!partition) return false;
    esp_err_t rc = read_key(ns, out);
#ifdef BRIDGE_LEGACY_WIFI
    // Compatibility only. No writes to desk_wifi or migration of its password.
    if (rc == ESP_ERR_NVS_NOT_FOUND && !strcmp(partition, "nvs"))
        return read_key("desk_wifi", out) == ESP_OK;
#endif
    return rc == ESP_OK && valid_setup(out->ssid, out->password);
}

bool wifi_store_commit(const Profile *in, bool remember, bool got_ip) {
    if (!partition || !remember || !got_ip || !valid_profile(in, sizeof(*in)) ||
        !valid_setup(in->ssid, in->password)) return false;
    nvs_handle_t h;
    if (nvs_open_from_partition(partition, ns, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t rc = nvs_set_blob(h, "profile", in, sizeof(*in));
    if (rc == ESP_OK) rc = nvs_commit(h);
    nvs_close(h);
    return rc == ESP_OK;
}
