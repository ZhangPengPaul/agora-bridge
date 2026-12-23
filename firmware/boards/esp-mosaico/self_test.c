// Factory-independent bring-up. No pairing, Wi-Fi, RTC, storage or audio playback.
// Only aggregate level is displayed. The LED bar is driven by the actual ADC.
#include "board.h"
#include "mic_button.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static Gate gate;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static lv_obj_t *bar, *caption, *level;
static int64_t now(void) { return esp_timer_get_time() / 1000; }

static void event(lv_event_t *e) {
    const lv_event_code_t code = lv_event_get_code(e);
    const int64_t t = now();
    portENTER_CRITICAL(&lock);
    mic_button_event(&gate, code, t);
    portEXIT_CRITICAL(&lock);
}

static void ui_tick(lv_timer_t *unused) {
    portENTER_CRITICAL(&lock);
    gate_ui_tick(&gate, now());
    portEXIT_CRITICAL(&lock);
}

static void draw(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101c32), 0);
    lv_obj_set_style_text_color(screen, lv_color_white(), 0);
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "ESP-Mosaico  /  OFFLINE TEST\n480 x 480    NO NETWORK");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 62);
    const uint32_t colors[] = {0xe23b40, 0x0ba66d, 0x377bef};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *block = lv_obj_create(screen);
        lv_obj_remove_style_all(block);
        lv_obj_set_size(block, 120, 116);
        lv_obj_set_pos(block, 52 + i * 128, 132);
        lv_obj_set_style_bg_opa(block, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(block, lv_color_hex(colors[i]), 0);
    }
    level = lv_bar_create(screen);
    lv_obj_set_size(level, 380, 32);
    lv_obj_set_pos(level, 50, 310);
    bar = lv_button_create(screen);
    lv_obj_set_size(bar, BOARD_WIDTH, PTT_BAR_HEIGHT);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(bar, event, LV_EVENT_ALL, NULL);
    caption = lv_label_create(bar);
    lv_obj_center(caption);
    lv_timer_create(ui_tick, 70, NULL);
}

static void status(bool open, bool error, int peak) {
    lvgl_port_lock(0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(error ? 0x475569 : open ? 0xd54233 : 0x057f70), 0);
    lv_label_set_text(caption, error ? "MIC ERROR" : open ? "MIC ON - TAP TO STOP" : "TAP TO TEST MIC");
    lv_bar_set_value(level, peak > 8192 ? 100 : peak * 100 / 8192, LV_ANIM_OFF);
    lvgl_port_unlock();
}

void app_main(void) {
    ESP_ERROR_CHECK(board_display_start());
    link_state(&gate, true);
    lvgl_port_lock(0);
    draw();
    lvgl_port_unlock();
    status(false, false, 0);
    ESP_ERROR_CHECK(board_backlight_on());
    bool open = false;
    uint32_t epoch = 0;
    int16_t samples[320];
    for (;;) {
        int64_t t = now();
        portENTER_CRITICAL(&lock);
        bool active = can_stream(&gate, t);
        uint32_t next = gate.epoch;
        portEXIT_CRITICAL(&lock);
        if (open && (!active || epoch != next)) {
            esp_err_t rc = board_mic_close();
            status(false, rc != ESP_OK, 0);
            if (rc != ESP_OK) return;
            ESP_LOGI("self_test", "mic off");
            open = false;
            continue;
        }
        if (!active) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        if (!open) {
            if (board_mic_open() != ESP_OK) {
                status(false, true, 0);
                return;
            }
            epoch = next;
            open = true;
            ESP_LOGI("self_test", "mic on, local only");
            continue;
        }
        if (board_mic_read(samples, 320) != ESP_OK) {
            board_mic_close();
            status(false, true, 0);
            return;
        }
        int peak = 0;
        for (int i = 0; i < 320; ++i) {
            int v = samples[i] < 0 ? -samples[i] : samples[i];
            if (v > peak) peak = v;
        }
        status(true, false, peak);
    }
}
