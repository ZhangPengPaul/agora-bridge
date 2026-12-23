#include "../macos/pipe.hpp"
#include <cassert>
#include <cstdio>
int main() {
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
    puts("PASS reconnect, wrong UID, mono PCM, bounded queue, no stale replay");
}
