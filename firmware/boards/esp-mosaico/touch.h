#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board_profile.h"

typedef struct {
    uint16_t x, y;
    bool down, blocked;
} MosaicoContact;

// Only consume a new CST9220 report. No IRQ means no change, not a release.
// A bad report cannot hold the microphone open or start a new press.
static inline void mosaico_report(MosaicoContact *c, bool ok, unsigned count,
                                   uint16_t x, uint16_t y) {
    if (ok && !count) {
        c->down = c->blocked = false;
    } else if (!ok || count != 1 || x >= BOARD_WIDTH || y >= BOARD_HEIGHT) {
        c->down = false;
        c->blocked = true;
    } else if (!c->blocked) {
        c->x = x;
        // Pin esp_lcd_touch_cst9220 0.1.0: HYN212 decoded Y increases upwards.
        c->y = BOARD_HEIGHT - 1 - y;
        c->down = true;
    }
}
