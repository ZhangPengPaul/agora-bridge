#pragma once
#include "../panel.h"
#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>
#include "esp_lvgl_port.h"

// Each board registers one landscape LVGL display and one aligned touch input.
// The microphone is constructed lazily on the first authorized press.
esp_err_t board_display_start(void);
esp_err_t board_backlight_on(void);
// Produce exactly 'count' signed 16 kHz mono samples per read. Non-codec
// boards can implement these three functions directly (for example, PDM).
esp_err_t board_mic_open(void);
esp_err_t board_mic_read(int16_t *mono, size_t count);
esp_err_t board_mic_close(void);
