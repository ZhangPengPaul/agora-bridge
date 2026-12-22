#pragma once
#include <stdbool.h>
#include <stdint.h>

// Explain the result of the existing driver; never decide the LVGL state.
typedef struct {
    const char *reason;
    int16_t raw_x, raw_y, x, y;
    int8_t n, event, id;
} TraceSample;

static inline TraceSample trace_decode(const uint8_t *data, bool accepted, int rc, int bar_y) {
    TraceSample s = {.reason = "I2C", .raw_x = -1, .raw_y = -1, .x = -1, .y = -1,
                     .n = -1, .event = -1, .id = -1};
    if (rc || !data) return s;
    s.n = data[0] & 15;
    if (!s.n) {
        s.reason = "EMPTY"; // the coordinate registers can contain the previous contact
        return s;
    }
    s.event = data[1] >> 6;
    s.id = data[3] >> 4;
    s.raw_x = ((data[1] & 15) << 8) | data[2];
    s.raw_y = ((data[3] & 15) << 8) | data[4];
    s.x = s.raw_y;
    s.y = 319 - s.raw_x;
    if (accepted) s.reason = s.y >= bar_y ? "BAR" : "OUT";
    else if (s.n > 1) s.reason = "MULTI";
    else if (s.event == 1) s.reason = "UP";
    else if (s.event == 3) s.reason = "EVENT";
    else s.reason = "RANGE";
    return s;
}
