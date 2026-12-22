#pragma once
#include "../session.hpp"
#include "config.hpp"
#include "inputs.hpp"
#include <memory>

enum class Issue {
    none, permission, display, pair, input, audioBusy, driver, changed, stranger,
    auth, rtc, screen, interrupted, network, boardLeft
};

struct Link {
    Pair pair;
    AudioPipe pipe;
    VirtualOutput output;
    Session session;
    Clock::time_point started = Clock::now();
    Link(const Pair &selected, bool share, VideoConfig video)
        : pair(selected), pipe(pair.board), output(pipe),
          session(pair, pipe, {}, share ? VideoInput::desktop : VideoInput::sdk, video) {}
};

// Owner: the AppKit main thread. SDK callbacks only update Session atomics.
// A disconnected peer never inherits the previous capture or its queued media.
class Runtime {
    // Freeze the chosen device and mode for all retries in this session.
    std::optional<Pair> selected;
    VideoConfig video;
    CoreInputs input;
    InputRoute<CoreInputs> route{input};
    std::unique_ptr<Link> link;
    ScreenTarget screen;
    RetryDelay retry;
    Clock::time_point nextTry{}, nextCheck{}, lastVideo{}, lastLevel{}, lastRestore{};
    unsigned lastCount = 0;
    unsigned drainErrors = 0;

    void retryAfter(Issue why) {
        // Input belongs to the running app, not an individual RTC connection.
        // Even with an active listener it stays virtual until pause or quit.
        link.reset();
        issue = why;
        nextTry = Clock::now() + std::chrono::seconds(retry.take());
    }
    void open() {
        if (screen.enabled()) {
            if (!sessionUnlocked()) return pause(Issue::display);
            if (!CGPreflightScreenCaptureAccess()) videoIssue = Issue::permission;
            if (!screen.validForMain(CGMainDisplayID())) videoIssue = Issue::display;
        }
        try {
            link = std::make_unique<Link>(selected.value(), screen.enabled(), video);
        } catch (const std::exception &) {
            return pause(Issue::pair);
        }
        try {
            link->output.start();
        } catch (const std::exception &) {
            return pause(Issue::driver);
        }
        auto result = route.acquire();
        if (result == RouteResult::changed) return pause(Issue::changed);
        if (result != RouteResult::ok)
            return pause(result == RouteResult::recording ? Issue::audioBusy : Issue::input);
        if (!route.active()) return pause(Issue::changed);
        link->session.start();
        issue = Issue::none;
        lastCount = drainErrors = 0;
        lastVideo = lastLevel = nextCheck = {};
    }

  public:
    bool enabled = false;
    Issue issue = Issue::none;
    Issue videoIssue = Issue::none;
    RouteResult restoration = RouteResult::ok;
    int errorCode = 0;
    Runtime() = default;
    Runtime(const Runtime &) = delete;
    Runtime &operator=(const Runtime &) = delete;
    ~Runtime() { pause(); }

    void pause(Issue why = Issue::none) {
        enabled = false;
        issue = why;
        videoIssue = Issue::none;
        link.reset();
        selected.reset();
        screen = {};
        restoration = route.restore();
        lastRestore = Clock::now();
    }
    RouteResult restore(bool confirm) {
        restoration = route.restore(confirm);
        return restoration;
    }
    bool routed() const { return route.active(); }
    void start(const Pair &pair, MediaProfile profile) {
        if (enabled) pause();
        if (restoration != RouteResult::ok) return;
        errorCode = 0;
        screen = {};
        if (profile.shareScreen) {
            if (!CGPreflightScreenCaptureAccess() && !CGRequestScreenCaptureAccess())
                return pause(Issue::permission);
            const auto id = CGMainDisplayID();
            if (!id || id == UINT32_MAX) return pause(Issue::display);
            screen = ScreenTarget::mainDisplay(id);
        }
        selected = pair;
        video = profile.video;
        enabled = true;
        issue = Issue::none;
        nextTry = {};
        retry.reset();
    }
    bool joined() const { return link && link->session.connected; }
    bool expiring() const { return link && link->session.tokenSoon; }
    bool online() const { return joined() && link->session.online && !link->session.failed; }
    bool receivingVoice() const { return online() && Clock::now() - lastLevel < 1400ms; }
    CGDirectDisplayID pinnedMain() const { return screen.id; }
    bool videoReady() const {
        return screen.enabled() && online() && videoIssue == Issue::none;
    }
    bool wantsVideo() const { return videoReady() && link->session.wantsDesktopFrame(); }
    void resetVideoMeter() { lastVideo = {}; }
    void submit(Jpeg frame) {
        if (!wantsVideo() || frame.bytes.empty()) return;
        auto &s = link->session;
        try {
            s.tickScreen(std::move(frame));
            if (s.jpegCount() != lastCount) {
                lastCount = s.jpegCount();
                lastVideo = Clock::now();
            }
        } catch (const std::exception &) {
            // Stop the video producer, not the BlackHole route or the RTC call.
            videoIssue = Issue::screen;
        }
    }
    PreviewSize dimensions() const { return link ? link->session.frameSize() : PreviewSize{}; }
    MenuPhase phase() const {
        return menuPhase(joined(), online(), videoReady() && lastVideo != Clock::time_point{} &&
                         Clock::now() - lastVideo < 3s);
    }
    int retrySeconds() const {
        return std::max(0, int(std::chrono::ceil<std::chrono::seconds>(nextTry - Clock::now()).count()));
    }

    void tick() try {
        const auto now = Clock::now();
        if (!enabled) {
            if (restoration != RouteResult::ok && now - lastRestore >= 1s) {
                restore(false);
                lastRestore = now;
            }
            return;
        }
        if (!link) {
            if (now >= nextTry) open();
            return;
        }
        auto &s = link->session;
        if (s.failed) {
            errorCode = s.rtcError.load();
            if (s.unpaired) return pause(Issue::stranger);
            if (errorCode == 101 || errorCode == 109 || errorCode == 110 || errorCode == 115)
                return pause(Issue::auth);
            return retryAfter(s.connected && s.seen && !s.online ? Issue::boardLeft : Issue::network);
        }
        if (now >= nextCheck) {
            nextCheck = now + 500ms;
            if (!link->output.valid()) return pause(Issue::driver);
            if (!routed()) return pause(Issue::changed);
            if (screen.enabled()) {
                if (!sessionUnlocked()) return pause(Issue::display);
                if (!CGPreflightScreenCaptureAccess()) videoIssue = Issue::permission;
                if (!screen.validForMain(CGMainDisplayID())) videoIssue = Issue::display;
            }
            if (s.connected && now - link->started > 10s) retry.reset();
            if (joinTimedOut(s.connected, std::chrono::duration<double>(now - link->started).count()))
                return retryAfter(Issue::network);
            if (link->pipe.peak.exchange(0) > 100) lastLevel = now;
            if (s.wrongFormat || drainErrors >= 100) return pause(Issue::rtc);
        }
        if (s.connected)
            drainErrors = s.drain() ? drainErrors + 1 : 0;
        if (s.captureStopped) videoIssue = Issue::screen;
    } catch (const std::exception &e) {
        fprintf(stderr, "Agora Bridge stopped: %s\n", e.what());
        if (!screen.enabled()) return pause(Issue::rtc);
        pause(CGPreflightScreenCaptureAccess() ? Issue::screen : Issue::permission);
    }
};
