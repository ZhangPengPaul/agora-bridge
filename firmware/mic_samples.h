#pragma once
#include "../panel.h"
#include <stdint.h>
#include <stddef.h>

#if BOARD_MIC_CHANNELS < 1 || BOARD_MIC_SLOT < 0 || BOARD_MIC_SLOT >= BOARD_MIC_CHANNELS
#error Invalid microphone slot
#endif
static inline int16_t board_sample(const int16_t *samples, size_t frame) {
    return samples[frame * BOARD_MIC_CHANNELS + BOARD_MIC_SLOT];
}
