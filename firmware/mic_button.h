#pragma once
#include "gate.h"
#include "lvgl.h"

// Shared by the RTC app and the offline microphone test. LVGL sends RELEASED
// before SHORT_CLICKED; neither repeated PRESSING nor generic CLICKED toggles.
static inline void mic_button_event(Gate *g, lv_event_code_t code, int64_t ms) {
    switch (code) {
    case LV_EVENT_PRESSED:
        gate_press(g, ms);
        break;
    case LV_EVENT_SHORT_CLICKED:
        gate_short_click(g, ms);
        break;
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_LONG_PRESSED:
        g->armed = false;
        break;
    default:
        break;
    }
}
