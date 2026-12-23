// On-device LVGL provisioning only. No access point, cloud or serial credentials.
#include "wifi_setup.h"
#include "board.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_attr.h"

typedef struct {
    lv_obj_t *root, *ssid, *password, *keyboard, *hint;
    SemaphoreHandle_t ready;
    bool remember, done;
} Setup;

// The main task waits without holding the LVGL lock. Only the UI task
// and the main task under the lock may access the form.
static Setup ui;

// Only a one-shot flag survives the local restart. No credentials in RTC RAM.
// Keep the form clear of the rounded glass on square Mosaico panels.
#ifndef BOARD_SETUP_INSET
#define BOARD_SETUP_INSET 0
#endif
#define CHANGE_WIFI_MAGIC 0x42574946u
static RTC_NOINIT_ATTR volatile uint32_t change_wifi;

bool wifi_setup_forced(void) {
    bool forced = esp_reset_reason() == ESP_RST_SW && change_wifi == CHANGE_WIFI_MAGIC;
    change_wifi = 0;
    return forced;
}

// Restarting closes RTC and the microphone before showing the keyboard again.
static void hold_top(lv_event_t *e) {
    static int64_t started;
    lv_obj_t *label = lv_event_get_user_data(e);
    const int64_t now = esp_timer_get_time();
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        started = now;
        break;
    case LV_EVENT_PRESSING:
        if (started && now - started >= 600000)
            lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
        if (started && now - started >= 3000000) {
            change_wifi = CHANGE_WIFI_MAGIC;
            esp_restart();
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        started = 0;
        lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
        break;
    default: break;
    }
}

void wifi_enable_reconfigure(void) {
    lvgl_port_lock(0);
    lv_obj_t *zone = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(zone);
    lv_obj_remove_flag(zone, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_flag(zone, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(zone, BOARD_WIDTH, 44);
    lv_obj_t *label = lv_label_create(zone);
    lv_label_set_text(label, "Hold 3s: restart Wi-Fi setup");
    lv_obj_set_style_bg_color(label, lv_color_hex(0x0d1927), 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_center(label);
    lv_obj_add_event_cb(zone, hold_top, LV_EVENT_ALL, label);
    lvgl_port_unlock();
}

static void action(const char *text, int x, int y, int width, lv_event_cb_t cb) {
    lv_obj_t *button = lv_button_create(ui.root);
    lv_obj_set_size(button, width, 36);
    lv_obj_set_style_pad_all(button, 0, 0);
    lv_obj_set_pos(button, x, y);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
}

static bool begin(void) {
    ui = (Setup){0};
    ui.ready = xSemaphoreCreateBinary();
    if (!ui.ready) return false;
    if (!lvgl_port_lock(1500)) {
        vSemaphoreDelete(ui.ready);
        return false;
    }
    ui.root = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(ui.root);
    lv_obj_set_size(ui.root, BOARD_WIDTH, BOARD_HEIGHT);
    lv_obj_set_style_pad_all(ui.root, BOARD_SETUP_INSET, 0);
    lv_obj_remove_flag(ui.root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui.root, lv_color_hex(0x0d1927), 0);
    lv_obj_set_style_bg_opa(ui.root, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(ui.root, lv_color_white(), 0);
    ui.hint = lv_label_create(ui.root);
    lv_obj_set_pos(ui.hint, 14, 10);
    return true;
}

static void finish(void) {
    lv_obj_delete(ui.root);
    vSemaphoreDelete(ui.ready);
    ui = (Setup){0};
    lvgl_port_unlock();
}

static void change(lv_event_t *e) { xSemaphoreGive(ui.ready); }

void wifi_save_failed(void) {
    if (!begin()) return;
    lv_label_set_text(ui.hint, "Connected, but Wi-Fi not saved.\nCheck NVS space.");
    lvgl_port_unlock();
    vTaskDelay(pdMS_TO_TICKS(3000));
    lvgl_port_lock(0);
    finish();
}

bool wifi_change_requested(void) {
    if (!begin()) return false;
    lv_label_set_text(ui.hint, "Wi-Fi auto-connect in 5 seconds\nLater: hold screen top for 3s");
    action("Change Wi-Fi", (BOARD_WIDTH - 170) / 2 - BOARD_SETUP_INSET, BOARD_HEIGHT / 2 - 18 - BOARD_SETUP_INSET, 170, change);
    lvgl_port_unlock();
    bool change_requested = xSemaphoreTake(ui.ready, pdMS_TO_TICKS(5000)) == pdTRUE;
    lvgl_port_lock(0);
    finish();
    return change_requested;
}

static void focus(lv_event_t *event) {
    lv_keyboard_set_textarea(ui.keyboard, lv_event_get_target(event));
}

static lv_obj_t *field(const char *placeholder, int y, bool password) {
    lv_obj_t *box = lv_textarea_create(ui.root);
    lv_textarea_set_one_line(box, true);
    lv_textarea_set_placeholder_text(box, placeholder);
    lv_textarea_set_max_length(box, password ? 63 : 32);
    lv_textarea_set_password_mode(box, password);
    if (password) lv_textarea_set_password_show_time(box, 0);
    lv_obj_set_pos(box, 8, y);
    lv_obj_set_size(box, BOARD_WIDTH - 2 * BOARD_SETUP_INSET - 136, 36);
    lv_obj_set_style_pad_all(box, 6, 0);
    lv_obj_add_event_cb(box, focus, LV_EVENT_CLICKED, NULL);
    return box;
}

static void submit(bool remember) {
    if (ui.done) return;
    if (!valid_setup(lv_textarea_get_text(ui.ssid), lv_textarea_get_text(ui.password))) {
        lv_label_set_text(ui.hint, "SSID 1-32 / Password 8-63 bytes");
        return;
    }
    ui.done = true;
    ui.remember = remember;
    xSemaphoreGive(ui.ready);
}
static void once(lv_event_t *e) { submit(false); }
static void save(lv_event_t *e) { submit(true); }
static void next(lv_event_t *e) {
    if (lv_keyboard_get_textarea(ui.keyboard) == ui.ssid)
        lv_keyboard_set_textarea(ui.keyboard, ui.password);
    else
        submit(ui.remember);
}

esp_err_t wifi_prompt(Profile *out, bool storage, bool retry, bool *remember) {
    if (!begin()) return ESP_ERR_NO_MEM;
    ui.remember = storage;
    lv_label_set_text(ui.hint, !storage ? "No storage / This session only" :
                     retry ? "Retry / Check 2.4 GHz Wi-Fi" : "Wi-Fi setup  /  2.4 GHz");
    ui.ssid = field("Network (SSID)", 32, false);
    ui.password = field("Wi-Fi password", 72, true);
    if (storage) action("Save + join", BOARD_WIDTH - 2 * BOARD_SETUP_INSET - 120, 32, 110, save);
    action("Use once", BOARD_WIDTH - 2 * BOARD_SETUP_INSET - 120, 72, 110, once);
    ui.keyboard = lv_keyboard_create(ui.root);
    lv_obj_set_size(ui.keyboard, BOARD_WIDTH - 2 * BOARD_SETUP_INSET, BOARD_HEIGHT - 2 * BOARD_SETUP_INSET - 112);
    lv_obj_set_style_pad_all(ui.keyboard, 2, 0);
    lv_obj_align(ui.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(ui.keyboard, ui.ssid);
    lv_obj_add_event_cb(ui.keyboard, next, LV_EVENT_READY, NULL);
    lvgl_port_unlock();
    xSemaphoreTake(ui.ready, portMAX_DELAY);
    lvgl_port_lock(0);
    const char *ssid = lv_textarea_get_text(ui.ssid);
    const char *pass = lv_textarea_get_text(ui.password);
    bool valid = valid_setup(ssid, pass);
    if (valid) {
        strlcpy(out->ssid, ssid, sizeof(out->ssid));
        strlcpy(out->password, pass, sizeof(out->password));
        *remember = ui.remember && storage;
    }
    lv_keyboard_set_textarea(ui.keyboard, NULL);
    lv_textarea_set_text(ui.password, "");
    lv_textarea_set_text(ui.ssid, "");
    finish();
    return valid ? ESP_OK : ESP_ERR_INVALID_ARG;
}
