#pragma once
#include <stdbool.h>
#include <stdint.h>

// Serialized by the board's critical section. A live UI, not a held finger,
// is required so that the user can always stop a hands-free session.
enum { GATE_UI_TIMEOUT_MS = 1000, GATE_REARM_MS = 150 };
typedef struct {
    bool connected, armed, open;
    uint32_t epoch;
    int64_t started_ms, last_ui_ms, rearm_ms;
} Gate;

static inline void revoke(Gate *g) {
    if (g->open)
        ++g->epoch;
    g->armed = g->open = false;
}
static inline void link_state(Gate *g, bool ready) {
    g->connected = ready;
    if (!ready)
        revoke(g);
}
static inline bool can_stream(Gate *g, int64_t ms) {
    if (!g->connected || ms - g->last_ui_ms >= GATE_UI_TIMEOUT_MS)
        revoke(g);
    return g->open;
}
static inline bool gate_ui_tick(Gate *g, int64_t ms) {
    bool active = can_stream(g, ms);
    g->last_ui_ms = ms;
    return active;
}
static inline void gate_press(Gate *g, int64_t ms) {
    // Stop on touch-down, even during mic startup. Its release cannot reopen.
    if (g->open) {
        revoke(g);
        g->rearm_ms = ms + GATE_REARM_MS;
        return;
    }
    g->armed = g->connected && ms >= g->rearm_ms;
    g->last_ui_ms = ms;
}
static inline void gate_short_click(Gate *g, int64_t ms) {
    if (!g->armed || !g->connected)
        return;
    g->armed = false;
    if (ms - g->last_ui_ms >= GATE_UI_TIMEOUT_MS)
        return;
    ++g->epoch;
    g->started_ms = g->last_ui_ms = ms;
    g->open = true;
}
