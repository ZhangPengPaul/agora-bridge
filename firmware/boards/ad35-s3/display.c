// AD35-S3 V1.1 / QM-Y1091-4832. The motherboard routes an 8-bit I80
// bus (not SPI or an RGB raster). See the hardware references in README.
#include "board.h"
#include "ad35.h"
#include "touch.h"
#ifdef BRIDGE_TOUCH_DIAG
#include "touch_diag.h"
#include "esp_timer.h"
#endif
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_lcd_io_i80.h"
#include "esp_lcd_panel_io.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if !CONFIG_SPIRAM_MODE_OCT
#error AD35-S3 needs a separate Octal PSRAM sdkconfig
#endif
_Static_assert(BOARD_WIDTH == 480 && BOARD_HEIGHT == 320, "landscape ST7796");
#define TAG "ad35"
#define STRIPE_BYTES (BOARD_WIDTH * 20 * 2)

static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t expander, touch;
static esp_lcd_panel_io_handle_t lcd;

i2c_master_bus_handle_t ad35_bus(void) { return bus; }

static esp_err_t attach(uint8_t address, i2c_master_dev_handle_t *out) {
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = address, .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus, address, 100), TAG, "I2C device 0x%02x missing", address);
    return i2c_master_bus_add_device(bus, &cfg, out);
}

static esp_err_t update(uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t old;
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(expander, &reg, 1, &old, 1, 100), TAG, "expander read");
    uint8_t cmd[] = {reg, (old & ~mask) | (value & mask)};
    return i2c_master_transmit(expander, cmd, sizeof(cmd), 100);
}

static esp_err_t reset_panel(void) {
    const i2c_master_bus_config_t cfg = {
        .i2c_port = AD35_I2C, .sda_io_num = AD35_SDA, .scl_io_num = AD35_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&cfg, &bus), TAG, "I2C");
    ESP_RETURN_ON_ERROR(attach(AD35_EXPANDER, &expander), TAG, "check board revision");
    uint8_t reg = 0x10, id;
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(expander, &reg, 1, &id, 1, 100), TAG, "AW9523 ID");
    ESP_RETURN_ON_FALSE(id == 0x23, ESP_ERR_NOT_FOUND, TAG, "unexpected expander; stop");
    // Shared LCD/TP reset P1.6, amplifier P1.5 always low. No whole-port writes.
    ESP_RETURN_ON_ERROR(update(0x03, 0x60, 0), TAG, "reset low");
    ESP_RETURN_ON_ERROR(update(0x13, 0x60, 0x60), TAG, "reset GPIO");
    ESP_RETURN_ON_ERROR(update(0x05, 0x60, 0), TAG, "reset output");
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_RETURN_ON_ERROR(update(0x03, 0x60, 0x40), TAG, "reset high");
    vTaskDelay(pdMS_TO_TICKS(180));
    return attach(AD35_TOUCH, &touch);
}

esp_err_t board_backlight_on(void) {
    // Only P1.0..P1.3 drive LEDK on this revision. Use current-limited LED mode.
    ESP_RETURN_ON_ERROR(update(0x11, 0x03, 0x01), TAG, "LED current");
    for (uint8_t reg = 0x20; reg <= 0x23; reg++) {
        uint8_t duty[] = {reg, 128};
        ESP_RETURN_ON_ERROR(i2c_master_transmit(expander, duty, sizeof(duty), 100), TAG, "LED duty");
    }
    return update(0x13, 0x0f, 0);
}

static esp_err_t start_lcd(void) {
    // Sample vendor panel straps before assigning these lines to the LCD peripheral.
    const gpio_config_t pins = {
        .pin_bit_mask = (1ULL << 9) | (1ULL << 18), .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&pins), TAG, "panel straps");
    vTaskDelay(pdMS_TO_TICKS(10));
    bool v2 = !gpio_get_level(9) || !gpio_get_level(18);
    const esp_lcd_i80_bus_config_t cfg = {
        .dc_gpio_num = AD35_DC, .wr_gpio_num = AD35_WR, .clk_src = LCD_CLK_SRC_DEFAULT,
        .data_gpio_nums = AD35_DATA, .bus_width = 8, .max_transfer_bytes = STRIPE_BYTES,
    };
    esp_lcd_i80_bus_handle_t i80 = NULL;
    ESP_RETURN_ON_ERROR(esp_lcd_new_i80_bus(&cfg, &i80), TAG, "LCD I80");
    const esp_lcd_panel_io_i80_config_t io = {
        .cs_gpio_num = -1, .pclk_hz = 20000000, .trans_queue_depth = 4,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8,
        .dc_levels = {.dc_idle_level = 0, .dc_cmd_level = 0, .dc_dummy_level = 0, .dc_data_level = 1},
        .flags.swap_color_bytes = true, // little-endian RGB565 -> panel, exactly once
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i80(i80, &io, &lcd), TAG, "panel IO");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(lcd, 0x11, NULL, 0), TAG, "sleep out");
    vTaskDelay(pdMS_TO_TICKS(120));
    // ST7796U DCS registers: MV + BGR, 16-bit pixels and per-panel analog settings.
    const struct { uint8_t cmd, n, data[8]; } init[] = {
        {0x36, 1, {0x28}}, {0x3a, 1, {0x55}},
        {0xf0, 1, {0xc3}}, {0xf0, 1, {0x96}},
        {0xb1, v2 ? 2 : 0, {0x90, 0x18}}, {0xb4, 1, {1}},
        {0xb5, v2 ? 0 : 1, {0x1e}}, {0xb7, 1, {0xc6}}, {0xb9, 2, {2, 0xe0}},
        {0xc0, 2, {v2 ? 0 : 0x80, v2 ? 0 : 0x16}}, {0xc1, 1, {v2 ? 0x16 : 0x19}},
        {0xc6, v2 ? 1 : 0, {0x80}}, {0xc2, 1, {0xa7}}, {0xc5, 1, {v2 ? 0 : 0x16}},
        {0xe8, 8, {0x40, 0x8a, 0, 0, 0x29, 0x19, 0xa5, 0x33}},
        {0xf0, 1, {0x3c}}, {0xf0, 1, {0x69}},
    };
    for (unsigned i = 0; i < sizeof(init) / sizeof(init[0]); ++i) {
        if (!init[i].n) continue;
        ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(lcd, init[i].cmd, init[i].data, init[i].n), TAG, "LCD init");
    }
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(lcd, 0x21, NULL, 0), TAG, "invert");
    return esp_lcd_panel_io_tx_param(lcd, 0x29, NULL, 0);
}

static bool flushed(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *context) {
    lv_display_flush_ready(context);
    return false;
}

static void flush(lv_display_t *disp, const lv_area_t *a, uint8_t *pixels) {
    uint8_t columns[] = {a->x1 >> 8, a->x1, a->x2 >> 8, a->x2};
    uint8_t rows[] = {a->y1 >> 8, a->y1, a->y2 >> 8, a->y2};
    if (esp_lcd_panel_io_tx_param(lcd, 0x2a, columns, sizeof(columns)) != ESP_OK ||
        esp_lcd_panel_io_tx_param(lcd, 0x2b, rows, sizeof(rows)) != ESP_OK ||
        esp_lcd_panel_io_tx_color(lcd, 0x2c, pixels, lv_area_get_size(a) * 2) != ESP_OK) {
        lv_display_flush_ready(disp);
        ESP_LOGE(TAG, "LCD transfer failed");
    }
}

static void read_touch(lv_indev_t *input, lv_indev_data_t *data) {
    uint8_t reg = 2, bytes[5];
    uint16_t x, y;
    data->state = LV_INDEV_STATE_RELEASED;
#ifdef BRIDGE_TOUCH_DIAG
    const int64_t start_us = esp_timer_get_time();
#endif
    esp_err_t rc = i2c_master_transmit_receive(touch, &reg, 1, bytes, sizeof(bytes), 20);
    static bool blocked;
    if (rc == ESP_OK && ad35_release(bytes)) {
        blocked = false;
    } else if (rc != ESP_OK || !ad35_touch(bytes, &x, &y)) {
        // Do not turn a failed read or a second finger into a tap.
        blocked = true;
        if (lv_indev_get_state(input) == LV_INDEV_STATE_PRESSED)
            lv_indev_wait_release(input);
    } else if (!blocked) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    }
#ifdef BRIDGE_TOUCH_DIAG
    touch_diag_sample(rc == ESP_OK ? bytes : NULL, data->state == LV_INDEV_STATE_PRESSED, rc, start_us);
#endif
}

static esp_err_t attach_lvgl(void) {
    void *stripe = heap_caps_malloc(STRIPE_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!stripe) return ESP_ERR_NO_MEM;
    lv_display_t *display = lv_display_create(BOARD_WIDTH, BOARD_HEIGHT);
    if (!display) {
        free(stripe);
        return ESP_ERR_NO_MEM;
    }
    const esp_lcd_panel_io_callbacks_t callbacks = {.on_color_trans_done = flushed};
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_register_event_callbacks(lcd, &callbacks, display), TAG, "DMA callback");
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, stripe, NULL, STRIPE_BYTES, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *input = lv_indev_create();
    if (!input) return ESP_ERR_NO_MEM;
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(input, display);
    lv_indev_set_read_cb(input, read_touch);
    return ESP_OK;
}

esp_err_t board_display_start(void) {
    ESP_RETURN_ON_ERROR(reset_panel(), TAG, "AD35 hardware check");
    ESP_RETURN_ON_ERROR(start_lcd(), TAG, "ST7796U");
    lvgl_port_cfg_t cfg = ESP_LVGL_PORT_INIT_CONFIG();
    cfg.task_affinity = 1;
    ESP_RETURN_ON_ERROR(lvgl_port_init(&cfg), TAG, "LVGL");
    if (!lvgl_port_lock(1500)) return ESP_ERR_TIMEOUT;
    esp_err_t err = attach_lvgl();
    lvgl_port_unlock();
    return err;
}
