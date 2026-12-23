#include "board.h"
#include "codec_input.h"
#include "mosaico.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev_defaults.h"

_Static_assert(BOARD_MIC_CHANNELS == 2 && BOARD_MIC_SLOT == 0, "ES8311: left microphone");

esp_codec_dev_handle_t board_microphone_create(void) {
    i2c_master_bus_handle_t bus = mosaico_bus();
    if (!bus || i2c_master_probe(bus, MOSAICO_CODEC_ADDR, 100) != ESP_OK) return NULL;

    // GPIO40 is ES8311 DOUT -> MCU RX. Never drive the speaker/DAC line on GPIO52.
    i2s_chan_handle_t rx = NULL;
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    i2s_std_config_t format = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = GPIO_NUM_54, .bclk = GPIO_NUM_37, .ws = GPIO_NUM_49,
                     .dout = I2S_GPIO_UNUSED, .din = GPIO_NUM_40},
    };
    format.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    if (i2s_new_channel(&channel, NULL, &rx) != ESP_OK) return NULL;
    if (i2s_channel_init_std_mode(rx, &format) != ESP_OK) {
        i2s_del_channel(rx);
        return NULL;
    }
    audio_codec_i2s_cfg_t i2s = {.port = I2S_NUM_0, .rx_handle = rx};
    audio_codec_i2c_cfg_t i2c = {
        .port = I2C_NUM_0, .addr = MOSAICO_CODEC_ADDR << 1, .bus_handle = bus,
    };
    const audio_codec_ctrl_if_t *ctrl = audio_codec_new_i2c_ctrl(&i2c);
    const audio_codec_data_if_t *data = audio_codec_new_i2s_data(&i2s);
    es8311_codec_cfg_t adc = {
        .ctrl_if = ctrl, .codec_mode = ESP_CODEC_DEV_WORK_MODE_ADC, .pa_pin = GPIO_NUM_NC,
        .use_mclk = true, .mclk_div = 256, .no_dac_ref = true,
    };
    const audio_codec_if_t *codec = ctrl && data ? es8311_codec_new(&adc) : NULL;
    if (codec) {
        esp_codec_dev_cfg_t cfg = {
            .dev_type = ESP_CODEC_DEV_TYPE_IN, .codec_if = codec, .data_if = data,
        };
        esp_codec_dev_handle_t result = esp_codec_dev_new(&cfg);
        if (result) return result;
        audio_codec_delete_codec_if(codec);
    }
    if (data) audio_codec_delete_data_if(data);
    if (ctrl) audio_codec_delete_ctrl_if(ctrl);
    i2s_del_channel(rx);
    return NULL;
}
