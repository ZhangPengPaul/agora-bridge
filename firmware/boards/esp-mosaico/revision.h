#pragma once
#include <stdbool.h>
#include <stdint.h>

// USER_DATA bits 0..15. GPIO56 is an output on v1.0 but is SDA on v1.2.
// Never probe candidate pin maps on a board with a blank or unknown revision.
typedef struct {
    int sda, scl, lcd_clock, lcd_reset;
    bool codec_power_gate;
} MosaicoPins;

static inline bool mosaico_pins(uint16_t revision, MosaicoPins *pins) {
    switch (revision) {
    case 0x0100:
        *pins = (MosaicoPins){.sda=0, .scl=1, .lcd_clock=44, .lcd_reset=42, .codec_power_gate=true};
        return true;
    case 0x0101: // Espressif BSP uses the v1.2 map for v1.1.
    case 0x0102:
        *pins = (MosaicoPins){.sda=56, .scl=3, .lcd_clock=42, .lcd_reset=44};
        return true;
    default:
        return false;
    }
}
