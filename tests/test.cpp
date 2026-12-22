#include "../firmware/gate.h"
#include "../macos/pipe.hpp"
#include <cassert>
#include <cstdio>
int main() {
    Gate g{};
    assert(!can_stream(&g, 1));
    press(&g, 10); // Neither a link opening mid-press nor a move arms a held finger.
    link_state(&g, true);
    heartbeat(&g, 20);
    assert(!can_stream(&g, 20));
    lift(&g);
    press(&g, 100);
    auto initial = g.epoch;
    assert(can_stream(&g, 100));
    heartbeat(&g, 200);
    assert(can_stream(&g, 325));
    assert(!can_stream(&g, 451)); // no LVGL heartbeat
    heartbeat(&g, 460);
    assert(!can_stream(&g, 460));
    lift(&g);
    press(&g, 500);
    assert(can_stream(&g, 501));
    link_state(&g, false);
    link_state(&g, true);
    heartbeat(&g, 503);
    assert(!can_stream(&g, 503) && g.epoch != initial);
    lift(&g);
    press(&g, 800);
    for (int i = 1; i < 300; i++)
        heartbeat(&g, 800 + i * 100);
    assert(can_stream(&g, 30799));
    assert(!can_stream(&g, 30800));
    press(&g, 30801);
    assert(!can_stream(&g, 30801));
    lift(&g);
    press(&g, 31000);
    lift(&g);
    assert(!can_stream(&g, 31000));
    AudioPipe p(42);
    short mono[480]{};
    mono[0] = 16384;
    mono[1] = -16384;
    float out[2 * 512]{};
    assert(!p.submit(42, mono, 480, 48000, 1));
    p.connected(true);
    p.peer(42, true);
    assert(!p.submit(9, mono, 480, 48000, 1));
    assert(!p.submit(42, mono, 480, 16000, 1));
    assert(!p.submit(42, mono, 480, 48000, 2));
    assert(!p.submit(42, nullptr, 480, 48000, 1));
    assert(p.submit(42, mono, 480, 48000, 1));
    p.render(out, 512);
    assert(out[0] == .5f && out[1] == .5f && out[2] == -.5f && out[3] == -.5f && out[961] == 0);
    assert(p.submit(42, mono, 480, 48000, 1));
    p.peer(42, false);
    p.peer(42, true);
    p.render(out, 512);
    for (float v : out)
        assert(v == 0);
    for (int i = 0; i < 100; i++)
        p.submit(42, mono, 480, 48000, 1);
    assert(p.dropped.load() > 0);
    p.connected(false);
    p.render(out, 512);
    for (float v : out)
        assert(v == 0);
    p.connected(true);
    assert(!p.submit(42, mono, 480, 48000, 1));
    p.peer(42, true);
    p.peer(99, true);
    assert(!p.submit(42, mono, 480, 48000, 1));
    puts("PASS hold/release, stale press, reconnect, wrong UID, mono PCM, bounded queue, no stale replay");
}
