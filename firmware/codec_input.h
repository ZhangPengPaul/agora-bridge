#pragma once
#include "esp_codec_dev.h"

// Board-specific codec creation, called only after a paired press.
esp_codec_dev_handle_t board_microphone_create(void);
