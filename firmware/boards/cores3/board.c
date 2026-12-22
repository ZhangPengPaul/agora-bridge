#include "board.h"
#include "codec_input.h"
#include "bsp/esp-bsp.h"

_Static_assert(BOARD_WIDTH == BSP_LCD_H_RES && BOARD_HEIGHT == BSP_LCD_V_RES, "CoreS3 panel mismatch");
#if !CONFIG_SPIRAM_MODE_QUAD
#error CoreS3 requires its own Quad PSRAM sdkconfig
#endif

esp_err_t board_display_start(void) {
    bsp_display_cfg_t config = {
        .lvgl_port_cfg = ESP_LVGL_PORT_INIT_CONFIG(),
        .buffer_size = BOARD_WIDTH * 20,
        .double_buffer = false,
        .flags = {.buff_dma = true},
    };
    config.lvgl_port_cfg.task_affinity = 1;
    return bsp_display_start_with_config(&config) ? ESP_OK : ESP_FAIL;
}

esp_err_t board_backlight_on(void) { return bsp_display_backlight_on(); }

esp_codec_dev_handle_t board_microphone_create(void) {
    return bsp_audio_codec_microphone_init();
}
