#include "session.hpp"
#include "duration.hpp"

static void stop(int) { interrupted = 1; }

static int listDisplays() {
    CGDirectDisplayID displays[32];
    uint32_t count = 0;
    if (CGGetActiveDisplayList(32, displays, &count) != kCGErrorSuccess || !count)
        return 1;
    for (uint32_t i = 0; i < count; ++i) {
        auto id = displays[i];
        auto mode = CGDisplayCopyDisplayMode(id);
        if (!mode)
            continue;
        printf("display=%u pixels=%zux%zu%s\n", id, CGDisplayModeGetPixelWidth(mode),
               CGDisplayModeGetPixelHeight(mode), CGDisplayIsMain(id) ? " main" : "");
        CGDisplayModeRelease(mode);
    }
    return 0;
}

int main(int argc, char **argv) try {
    setbuf(stdout, nullptr);
    umask(0077);
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    std::signal(SIGHUP, stop);
    if (argc == 2 && std::string(argv[1]) == "--displays")
        return listDisplays();
    if (argc == 2 && std::string(argv[1]) == "--check") {
        AudioPipe p(1);
        VirtualOutput out(p);
        out.start();
        std::this_thread::sleep_for(450ms);
        printf("BlackHole 2ch silent render frames=%lu\n", out.rendered.load());
        return out.valid() && out.rendered > 0 ? 0 : 1;
    }
    const bool boardProbe = argc == 4 && std::string(argv[1]) == "--board-probe";
    const bool mainScreen = argc == 5 && std::string_view(argv[4]) == "--jpeg-main";
    if ((argc != 4 && !mainScreen && argc != 6) ||
        (!boardProbe && std::string(argv[1]) != "--probe" && std::string(argv[1]) != "--blackhole")) {
        fputs("Usage: agora-bridge-cli --check | --displays | --board-probe mac.agorapair seconds | (--probe|--blackhole) mac.agorapair (seconds|forever) "
              "[--jpeg-main|--jpeg-window ID|--jpeg-display ID]\n", stderr);
        return 2;
    }
    const int seconds = parseDuration(argv[3]);
    bool live = std::string(argv[1]) == "--blackhole";
    ScreenTarget target;
    if (mainScreen)
        target = ScreenTarget::mainDisplay(CGMainDisplayID());
    else if (argc == 6)
        target = ScreenTarget::parse(argv[4], argv[5]);
    Pair pair(argv[2]);
    AudioPipe pipe(pair.board);
    VirtualOutput out(pipe);
    if (live)
        out.start();
    puts(live ? "Routing paired audio to BlackHole 2ch" : "Audio probe only, no audio output");
    Session session(pair, pipe, target, boardProbe ? VideoInput::probe : VideoInput::sdk);
    session.start();
    const auto start = Clock::now();
    const auto end = seconds ? start + std::chrono::seconds(seconds) : Clock::time_point::max();
    auto next = start, report = start;
    unsigned last = 0, errors = 0;
    while (!interrupted && !session.failed && Clock::now() < end) {
        session.tickScreen();
        if (session.connected && session.drain() != 0)
            ++errors;
        if (!live) {
            float mute[960];
            pipe.render(mute, 480);
        }
        if (Clock::now() >= report) {
            if (live && !out.valid())
                throw std::runtime_error("Virtual output unavailable; stopping");
            if (!session.connected && Clock::now() - start > 25s)
                throw std::runtime_error("RTC connection timeout");
            unsigned n = pipe.accepted.load(), peak = pipe.peak.exchange(0);
            if (last != n || peak)
                printf("rx=%u peak=%u overflow=%u\n", n - last, peak, pipe.dropped.load());
            last = n;
            report = Clock::now() + 1s;
        }
        next += 10ms;
        if (next < Clock::now() - 30ms)
            next = Clock::now();
        if (target.enabled())
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, false);
        std::this_thread::sleep_until(next);
    }
    printf("summary: connected=%d board_seen=%d frames=%u invalid=%u drain_errors=%u\n",
           int(session.connected.load()), int(session.seen.load()), pipe.accepted.load(),
           session.wrongFormat.load(), errors);
    if (target.enabled() || boardProbe)
        printf("JPEG total submitted=%u\n", session.jpegCount());
    const bool ok = !session.failed && session.connected && session.seen && !session.wrongFormat &&
                    (!(target.enabled() || boardProbe) || session.jpegCount() > 0);
    return ok ? 0 : 1;
} catch (const std::exception &e) {
    fprintf(stderr, "Stopped: %s\n", e.what());
    return 2;
}
