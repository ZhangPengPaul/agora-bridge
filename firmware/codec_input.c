#include "board.h"
#include "codec_input.h"
#include "mic_samples.h"

static esp_codec_dev_handle_t mic;
static int16_t raw[960 * BOARD_MIC_CHANNELS]; // up to 60 ms at 16 kHz
static bool opened;

esp_err_t board_mic_open(void) {
    if (opened) return ESP_ERR_INVALID_STATE;
    if (!mic) mic = board_microphone_create();
    if (!mic) return ESP_ERR_NOT_FOUND;
    esp_codec_dev_sample_info_t format = {
        .sample_rate = 16000, .bits_per_sample = 16, .channel = BOARD_MIC_CHANNELS,
        .channel_mask = (1u << BOARD_MIC_CHANNELS) - 1,
    };
    int rc = esp_codec_dev_open(mic, &format);
    if (rc == ESP_OK) rc = esp_codec_dev_set_in_gain(mic, BOARD_MIC_GAIN_DB);
    if (rc != ESP_OK) {
        esp_codec_dev_close(mic);
        return rc;
    }
    opened = true;
    return ESP_OK;
}

esp_err_t board_mic_read(int16_t *mono, size_t count) {
    if (!opened) return ESP_ERR_INVALID_STATE;
    if (!mono || !count || count > 960) return ESP_ERR_INVALID_ARG;
    int rc = esp_codec_dev_read(mic, raw, count * BOARD_MIC_CHANNELS * sizeof(int16_t));
    if (rc == ESP_OK) {
        for (size_t i = 0; i < count; i++) mono[i] = board_sample(raw, i);
    }
    return rc;
}

esp_err_t board_mic_close(void) {
    if (!opened) return ESP_ERR_INVALID_STATE;
    opened = false;
    return esp_codec_dev_close(mic);
}
