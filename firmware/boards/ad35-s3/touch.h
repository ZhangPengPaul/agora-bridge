#pragma once
#include <stdbool.h>
#include <stdint.h>

// Only zero contacts or a single UP event can finish a tap.
static inline bool ad35_release(const uint8_t data[5]) {
    unsigned count = data[0] & 15;
    return count == 0 || (count == 1 && (data[1] >> 6) == 1);
}

// FT6336U registers 0x02..0x06. The panel's 90-degree orientation
// mirrors the native X coordinate before exchanging the two axes.
static inline bool ad35_touch(const uint8_t data[5], uint16_t *x, uint16_t *y) {
    unsigned event = data[1] >> 6;
    if ((data[0] & 15) != 1 || (event != 0 && event != 2)) return false;
    uint16_t raw_x = ((data[1] & 15) << 8) | data[2];
    uint16_t raw_y = ((data[3] & 15) << 8) | data[4];
    if (raw_x >= 320 || raw_y >= 480) return false;
    *x = raw_y;
    *y = 319 - raw_x;
    return true;
}
