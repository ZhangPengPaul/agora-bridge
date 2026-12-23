// ESP-Mosaico CO5300/CST9220. Panel register settings adapted for this LVGL
// port from Espressif esp-mosaico-bsp 587a20e, onboard/display.c (Apache-2.0).
// Copyright 2026 Espressif Systems (Shanghai) CO LTD.
#include "board.h"
#include "mosaico.h"
#include "revision.h"
#include "touch.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_cst9220.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/gpio_reg.h"
#include "soc/soc.h"
#include "tinyusb.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_console.h"
#include "tinyusb_default_config.h"

#if !CONFIG_IDF_TARGET_ESP32S31 || !CONFIG_SPIRAM_MODE_OCT
#error ESP-Mosaico requires ESP32-S31 and Octal PSRAM
#endif

#define TAG "mosaico"
#define RAIL GPIO_NUM_60
#define STRIPE_PIXELS (BOARD_WIDTH * 20)

static esp_lcd_panel_handle_t panel;
static i2c_master_bus_handle_t bus;
static esp_lcd_touch_handle_t touch;
static uint32_t report_pending;
static MosaicoContact contact;

i2c_master_bus_handle_t mosaico_bus(void) { return bus; }

// Native USB HS is not a USB/UART bridge. Expose a CDC log port only, no UAC.
static esp_err_t start_console(void) {
    tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG();
    ESP_RETURN_ON_ERROR(tinyusb_driver_install(&usb), TAG, "USB HS");
    const tinyusb_config_cdcacm_t cdc = {.cdc_port = TINYUSB_CDC_ACM_0};
    ESP_RETURN_ON_ERROR(tinyusb_cdcacm_init(&cdc), TAG, "CDC");
    return tinyusb_console_init(cdc.cdc_port);
}

static esp_err_t drive(gpio_num_t pin, gpio_mode_t mode, int level) {
    gpio_config_t cfg = {.pin_bit_mask = UINT64_C(1) << pin, .mode = mode};
    ESP_RETURN_ON_ERROR(gpio_set_level(pin, level), TAG, "preset level");
    ESP_RETURN_ON_ERROR(gpio_config(&cfg), TAG, "set output");
    return gpio_hold_dis(pin);
}

// The active-low rail also supplies the expansion connectors. Avoid toggling
// an already powered rail; otherwise ramp it over 50 ms per the board BSP.
static esp_err_t ramp_rail(void) {
    const uint32_t mask = 1u << (RAIL - 32);
    if ((REG_READ(GPIO_ENABLE1_REG) & mask) && !(REG_READ(GPIO_OUT1_REG) & mask))
        return drive(RAIL, GPIO_MODE_OUTPUT, 0);
    ESP_RETURN_ON_ERROR(drive(RAIL, GPIO_MODE_OUTPUT, 1), TAG, "hold rail off");
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_1,
        .freq_hz = 100000, .duty_resolution = LEDC_TIMER_8_BIT, .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t pwm = {
        .gpio_num = RAIL, .speed_mode = timer.speed_mode, .channel = LEDC_CHANNEL_1,
        .timer_sel = timer.timer_num, .duty = 255,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "rail timer");
    esp_err_t rc = ledc_channel_config(&pwm);
    if (rc == ESP_OK) {
        // This board initializes power before any other PWM users.
        rc = ledc_fade_func_install(0);
        if (rc == ESP_OK) {
            rc = ledc_set_fade_time_and_start(pwm.speed_mode, pwm.channel, 0, 50, LEDC_FADE_WAIT_DONE);
            ledc_fade_func_uninstall();
        }
        esp_err_t stop = ledc_stop(pwm.speed_mode, pwm.channel, rc == ESP_OK ? 0 : 1);
        if (rc == ESP_OK) rc = stop;
    }
    ESP_RETURN_ON_ERROR(drive(RAIL, GPIO_MODE_OUTPUT, rc == ESP_OK ? 0 : 1), TAG, "rail GPIO");
    return rc;
}

static esp_err_t power_and_i2c(const MosaicoPins *pins) {
    ESP_RETURN_ON_ERROR(drive(GPIO_NUM_57, GPIO_MODE_OUTPUT_OD, 1), TAG, "release shutdown");
    ESP_RETURN_ON_ERROR(drive(GPIO_NUM_45, GPIO_MODE_OUTPUT, 0), TAG, "mute amplifier");
    ESP_RETURN_ON_ERROR(ramp_rail(), TAG, "3.3V soft start");
    if (pins->codec_power_gate) {
        ESP_RETURN_ON_ERROR(drive(GPIO_NUM_56, GPIO_MODE_OUTPUT, 1), TAG, "v1.0 codec power");
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0, .sda_io_num = pins->sda, .scl_io_num = pins->scl,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,
    };
    return i2c_new_master_bus(&cfg, &bus);
}

// Sleep out, vendor page, RGB565, dim until the UI is ready, 480x480 window.
// No tearing-effect interrupt: update aligned partial stripes over QSPI.
#define PARAM(reg, val) {reg, (const uint8_t[]){val}, 1, 0}
static const co5300_lcd_init_cmd_t setup[] = {
    {0x11, NULL, 0, 600},
    PARAM(0xFE, 0x20), PARAM(0x19, 0x10), PARAM(0x1C, 0xA0), PARAM(0xFE, 0),
    PARAM(0xC4, 0x80), PARAM(0x3A, 0x55), PARAM(0x53, 0x20),
    PARAM(0x51, 0x00), PARAM(0x63, 0xFF),
    {0x2A, (const uint8_t[]){0, 0, 1, 0xDF}, 4, 0},
    {0x2B, (const uint8_t[]){0, 0, 1, 0xDF}, 4, 0},
    {0x29, NULL, 0, 600},
};
#undef PARAM

static esp_err_t start_panel(const MosaicoPins *pins, esp_lcd_panel_io_handle_t *io) {
    spi_bus_config_t spi = CO5300_PANEL_BUS_QSPI_CONFIG(pins->lcd_clock, 36, 51, 35, 9, 2 * STRIPE_PIXELS);
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &spi, SPI_DMA_CH_AUTO), TAG, "QSPI");
    esp_lcd_panel_io_spi_config_t link = CO5300_PANEL_IO_QSPI_CONFIG(GPIO_NUM_50, NULL, NULL);
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(SPI2_HOST, &link, io), TAG, "panel link");
    co5300_vendor_config_t vendor = {
        .init_cmds = setup, .init_cmds_size = sizeof(setup) / sizeof(setup[0]),
        .flags.use_qspi_interface = true,
    };
    esp_lcd_panel_dev_config_t cfg = {
        .reset_gpio_num = pins->lcd_reset, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16, .vendor_config = &vendor,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_co5300(*io, &cfg, &panel), TAG, "CO5300");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "panel reset");
    return esp_lcd_panel_init(panel);
}

static void touch_irq(esp_lcd_touch_handle_t handle) {
    __atomic_store_n(&report_pending, 1u, __ATOMIC_RELEASE);
}

static esp_err_t start_touch(void) {
    esp_lcd_panel_io_i2c_config_t link = ESP_LCD_TOUCH_IO_I2C_CST9220_CONFIG();
    link.scl_speed_hz = 400000;
    link.transaction_timeout_ms = 60;
    esp_lcd_panel_io_handle_t io;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &link, &io), TAG, "touch I2C");
    esp_lcd_touch_config_t cfg = {
        .x_max = BOARD_WIDTH - 1, .y_max = BOARD_HEIGHT - 1, .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = MOSAICO_TOUCH_INT, .levels.interrupt = 0, .interrupt_callback = touch_irq,
    };
    return esp_lcd_touch_new_i2c_cst9220(io, &cfg, &touch);
}

static void read_touch(lv_indev_t *dev, lv_indev_data_t *data) {
    // An acknowledged HYN212 report is not readable a second time. Capture
    // short IRQs too; the controller need not repeat a stationary contact.
    bool ready = gpio_get_level(MOSAICO_TOUCH_INT) == 0;
    if (__atomic_exchange_n(&report_pending, 0u, __ATOMIC_ACQ_REL) || ready) {
        esp_lcd_touch_point_data_t points[2] = {0};
        uint8_t count = 0;
        esp_err_t err = esp_lcd_touch_read_data(touch);
        if (err == ESP_OK) err = esp_lcd_touch_get_data(touch, points, &count, 2);
        mosaico_report(&contact, err == ESP_OK, count, points[0].x, points[0].y);
        // Invalid reports look like a release to LVGL. Cancel rather than click.
        if (contact.blocked && lv_indev_get_state(dev) == LV_INDEV_STATE_PRESSED)
            lv_indev_wait_release(dev);
    }
    data->state = contact.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->point.x = contact.x;
    data->point.y = contact.y;
}

static void align_area(lv_area_t *area) {
    area->x1 &= ~3;
    area->x2 |= 3;
    area->y1 &= ~1;
    area->y2 |= 1;
}

esp_err_t board_display_start(void) {
    uint16_t revision = 0;
    MosaicoPins pins;
    esp_err_t rc = esp_efuse_read_field_blob(ESP_EFUSE_USER_DATA, &revision, 16);
    if (start_console() != ESP_OK) ESP_LOGW(TAG, "USB CDC unavailable");
    ESP_RETURN_ON_ERROR(rc, TAG, "read board version");
    ESP_RETURN_ON_FALSE(mosaico_pins(revision, &pins), ESP_ERR_NOT_SUPPORTED, TAG,
                        "unknown board version 0x%04x; no pin map selected", (unsigned)revision);
    ESP_LOGI(TAG, "CoreBoard %u.%u", revision >> 8, revision & 255);
    ESP_RETURN_ON_ERROR(power_and_i2c(&pins), TAG, "power and I2C");
    esp_lcd_panel_io_handle_t io = NULL;
    ESP_RETURN_ON_ERROR(start_panel(&pins, &io), TAG, "display");
    ESP_RETURN_ON_ERROR(start_touch(), TAG, "CST9220");
    lvgl_port_cfg_t lv = ESP_LVGL_PORT_INIT_CONFIG();
    lv.task_affinity = 1;
    ESP_RETURN_ON_ERROR(lvgl_port_init(&lv), TAG, "LVGL");
    const lvgl_port_display_cfg_t cfg = {
        .io_handle = io, .panel_handle = panel, .hres = BOARD_WIDTH, .vres = BOARD_HEIGHT,
        .buffer_size = STRIPE_PIXELS, .double_buffer = true, .color_format = LV_COLOR_FORMAT_RGB565,
        .rounder_cb = align_area, .flags = {.buff_dma = true, .swap_bytes = true},
    };
    lv_display_t *disp = lvgl_port_add_disp(&cfg);
    if (!disp) return ESP_ERR_NO_MEM;
    if (!lvgl_port_lock(1500)) return ESP_ERR_TIMEOUT;
    lv_indev_t *input = lv_indev_create();
    if (input) {
        lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
        lv_indev_set_display(input, disp);
        lv_indev_set_read_cb(input, read_touch);
    }
    lvgl_port_unlock();
    return input ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t board_backlight_on(void) {
    if (!lvgl_port_lock(1500)) return ESP_ERR_TIMEOUT;
    esp_err_t rc = esp_lcd_panel_co5300_set_brightness(panel, 55);
    lvgl_port_unlock();
    return rc;
}
