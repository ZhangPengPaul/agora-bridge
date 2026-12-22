#include "network.h"
#include "../panel.h"
#include "profile.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "wifi_setup.h"
#include "wifi_store.h"

#define TAG "bridge_net"
#define RUNNING BIT0
#define HAS_IP BIT1
static EventGroupHandle_t events;
static bridge_network_cb report;

static void changed(void *ctx, esp_event_base_t base, int32_t event, void *data) {
    if (!(xEventGroupGetBits(events) & RUNNING)) return;
    if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP) {
        report(true, 0);
        xEventGroupSetBits(events, HAS_IP);
        ESP_LOGI(TAG, "Wi-Fi ready");
        return;
    }
    int reason = event == WIFI_EVENT_STA_DISCONNECTED ?
                 ((wifi_event_sta_disconnected_t *)data)->reason : 0;
    xEventGroupClearBits(events, HAS_IP);
    report(false, reason);
    if (reason) ESP_LOGW(TAG, "Wi-Fi disconnected reason=%d", reason);
    esp_wifi_connect();
}

static esp_err_t connect_profile(const Profile *p) {
    wifi_config_t cfg = {0};
    memcpy(cfg.sta.ssid, p->ssid, strlen(p->ssid));
    memcpy(cfg.sta.password, p->password, strlen(p->password));
    cfg.sta.threshold.authmode = p->password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    esp_err_t rc = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    explicit_bzero(&cfg, sizeof(cfg));
    if (rc != ESP_OK) return rc;
    xEventGroupClearBits(events, HAS_IP);
    xEventGroupSetBits(events, RUNNING);
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "Wi-Fi start");
    return esp_wifi_set_ps(WIFI_PS_NONE);
}

esp_err_t bridge_network_start(bridge_network_cb state) {
    report = state;
    events = xEventGroupCreate();
    if (!events) return ESP_ERR_NO_MEM;
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "event loop");
    if (!esp_netif_create_default_wifi_sta()) return ESP_FAIL;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = false;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), TAG, "Wi-Fi init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "volatile Wi-Fi");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "station");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_START, changed, NULL), TAG, "start");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, changed, NULL), TAG, "disconnect");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, changed, NULL), TAG, "ip");

    Profile p = {0};
    bool storage = wifi_store_init();
    bool saved = storage && wifi_store_load(&p);
    bool prompt = wifi_setup_forced() || !saved || wifi_change_requested();
    bool retry = false;
    esp_err_t err;
    for (;;) {
        bool remember = false;
        if (prompt) {
            explicit_bzero(&p, sizeof(p));
            err = wifi_prompt(&p, storage, retry, &remember);
            if (err != ESP_OK) break;
        }
        err = connect_profile(&p);
        if (err != ESP_OK) break;
        const bool got_ip = (xEventGroupWaitBits(events, HAS_IP, pdFALSE, pdFALSE,
                                                 pdMS_TO_TICKS(20000)) & HAS_IP) != 0;
        if (got_ip) {
            if (remember && !wifi_store_commit(&p, remember, got_ip)) {
                ESP_LOGW(TAG, "Wi-Fi connected but not saved");
                wifi_save_failed();
            }
            break;
        }
        // Do not promote a failed candidate, or leak its IP event into a retry.
        xEventGroupClearBits(events, RUNNING | HAS_IP);
        err = esp_wifi_stop();
        if (err != ESP_OK) break;
        report(false, 0);
        prompt = retry = true;
    }
    explicit_bzero(&p, sizeof(p));
    return err;
}
