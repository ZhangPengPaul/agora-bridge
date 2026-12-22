#pragma once
#include <stdbool.h>
#include <stdint.h>

// Serialized by the board's critical section. Every new press gets a fresh epoch.
typedef struct {
    bool connected, down, open;
    uint32_t epoch;
    int64_t started_ms, last_touch_ms;
} Gate;

static inline void revoke(Gate *g) {
    if (g->open)
        ++g->epoch;
    g->open = false;
}
static inline void link_state(Gate *g, bool ready) {
    g->connected = ready;
    if (!ready)
        revoke(g);
}
static inline void lift(Gate *g) {
    revoke(g);
    g->down = false;
}
static inline void press(Gate *g, int64_t ms) {
    if (g->down)
        return;
    g->down = true;
    if (!g->connected)
        return;
    ++g->epoch;
    g->started_ms = g->last_touch_ms = ms;
    g->open = true;
}
static inline bool can_stream(Gate *g, int64_t ms) {
    if (!g->connected || ms - g->last_touch_ms >= 250 || ms - g->started_ms >= 30000)
        revoke(g);
    return g->open;
}
static inline void heartbeat(Gate *g, int64_t ms) {
    if (can_stream(g, ms))
        g->last_touch_ms = ms;
}
