#include "board.h"
#include "codec_input.h"
#include "ad35.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"

_Static_assert(BOARD_MIC_CHANNELS == 2, "AD35 uses stereo I2S, not CoreS3 TDM");

esp_codec_dev_handle_t board_microphone_create(void) {
    // Called once, after pressing PTT. MIC1+MIC2 are on SDOUT1; MIC3 is
    // the speaker reference. Never allocate a TX channel or enable the PA.
    if (i2c_master_probe(ad35_bus(), ES7210_CODEC_DEFAULT_ADDR >> 1, 80) != ESP_OK) {
        ESP_LOGE("ad35", "ES7210 not detected");
        return NULL;
    }
    i2s_chan_handle_t rx = NULL;
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    i2s_std_config_t format = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = AD35_MCLK, .bclk = AD35_BCLK, .ws = AD35_WS,
                     .dout = I2S_GPIO_UNUSED, .din = AD35_DIN},
    };
    if (i2s_new_channel(&channel, NULL, &rx) != ESP_OK) return NULL;
    if (i2s_channel_init_std_mode(rx, &format) != ESP_OK) {
        i2s_del_channel(rx);
        return NULL;
    }
    audio_codec_i2s_cfg_t port = {.port = I2S_NUM_0, .rx_handle = rx};
    audio_codec_i2c_cfg_t bus = {
        .port = AD35_I2C, .addr = ES7210_CODEC_DEFAULT_ADDR, .bus_handle = ad35_bus(),
    };
    const audio_codec_data_if_t *stream = audio_codec_new_i2s_data(&port);
    const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&bus);
    const audio_codec_if_t *adc = NULL;
    if (stream && ctrl) {
        es7210_codec_cfg_t chip = {.ctrl_if = ctrl, .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2};
        adc = es7210_codec_new(&chip);
        if (adc) {
            esp_codec_dev_cfg_t config = {
                .dev_type = ESP_CODEC_DEV_TYPE_IN, .data_if = stream, .codec_if = adc,
            };
            esp_codec_dev_handle_t mic = esp_codec_dev_new(&config);
            if (mic) return mic;
        }
    }
    if (adc) audio_codec_delete_codec_if(adc);
    if (ctrl) audio_codec_delete_ctrl_if(ctrl);
    if (stream) audio_codec_delete_data_if(stream);
    i2s_del_channel(rx);
    return NULL;
}
