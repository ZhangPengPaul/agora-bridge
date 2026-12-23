#include "../firmware/mic_button.h"
#include <assert.h>
#include <stdio.h>

static void release_tap(Gate *g, int64_t t) {
    // LVGL 9 delivers RELEASED before the short click, then a generic click.
    mic_button_event(g, LV_EVENT_RELEASED, t);
    mic_button_event(g, LV_EVENT_SHORT_CLICKED, t);
    mic_button_event(g, LV_EVENT_CLICKED, t);
}

static void tap(Gate *g, int64_t t) {
    mic_button_event(g, LV_EVENT_PRESSED, t);
    mic_button_event(g, LV_EVENT_PRESSING, t + 20);
    release_tap(g, t + 50);
}

int main(void) {
    Gate g = {0};
    assert(!can_stream(&g, 0));
    tap(&g, 10); // offline
    mic_button_event(&g, LV_EVENT_PRESSED, 100);
    link_state(&g, true);
    release_tap(&g, 150);
    assert(!can_stream(&g, 150));

    mic_button_event(&g, LV_EVENT_PRESSED, 200);
    assert(!can_stream(&g, 200)); // no capture on initial contact
    mic_button_event(&g, LV_EVENT_PRESS_LOST, 230);
    release_tap(&g, 250);
    assert(!can_stream(&g, 250));
    mic_button_event(&g, LV_EVENT_PRESSED, 300);
    mic_button_event(&g, LV_EVENT_LONG_PRESSED, 750);
    mic_button_event(&g, LV_EVENT_LONG_PRESSED_REPEAT, 850);
    mic_button_event(&g, LV_EVENT_RELEASED, 900);
    mic_button_event(&g, LV_EVENT_CLICKED, 900);
    assert(!can_stream(&g, 900));

    tap(&g, 1000);
    assert(can_stream(&g, 1050));
    uint32_t epoch = g.epoch;
    release_tap(&g, 1060); // duplicate release, not a new tap
    for (int64_t t = 1120; t <= 71050; t += 70) {
        gate_ui_tick(&g, t); // no finger, only the UI is still alive
        assert(can_stream(&g, t + 50) && g.epoch == epoch);
    }
    mic_button_event(&g, LV_EVENT_PRESSED, 71200);
    assert(!can_stream(&g, 71200) && g.epoch != epoch); // reject an in-flight frame
    release_tap(&g, 71240);
    tap(&g, 71260); // contact bounce after stopping must not reopen the mic
    assert(!can_stream(&g, 71310));

    tap(&g, 72000);
    assert(can_stream(&g, 72050));
    tap(&g, 72070); // stopping is never debounced, including during mic startup
    assert(!can_stream(&g, 72120));
    mic_button_event(&g, LV_EVENT_PRESSED, 72500);
    link_state(&g, false);
    link_state(&g, true);
    release_tap(&g, 72550);
    assert(!can_stream(&g, 72550));

    tap(&g, 73000);
    epoch = g.epoch;
    assert(can_stream(&g, 73050));
    link_state(&g, false);
    link_state(&g, true);
    gate_ui_tick(&g, 73100);
    assert(!can_stream(&g, 73100) && epoch != g.epoch);
    tap(&g, 73500);
    assert(can_stream(&g, 73550));
    assert(!can_stream(&g, 73550 + GATE_UI_TIMEOUT_MS));
    gate_ui_tick(&g, 75000);
    assert(!can_stream(&g, 75000));
    tap(&g, 76000);
    gate_ui_tick(&g, 76050 + GATE_UI_TIMEOUT_MS); // a late UI tick cannot revive the mic
    assert(!can_stream(&g, 78000));
    puts("PASS mic taps: boot muted, 70s hands-free, stop, bounce, cancel, reconnect, UI stall");
}
