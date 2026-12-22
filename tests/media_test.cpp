// No app launch, network, device I/O, screen or real pairing.
#include "../macos/menu/inputs.hpp"
#include "../macos/menu/config.hpp"
#include <CoreGraphics/CoreGraphics.h>
#include <cassert>
#include <random>

static unsigned displayCalls = 0;
#define CGPreflightScreenCaptureAccess() (++displayCalls, false)
#define CGRequestScreenCaptureAccess() (++displayCalls, false)
#define CGMainDisplayID() (++displayCalls, 42u)
struct NoInputs {
    std::string current() const { std::abort(); }
    std::string previous() const { return {}; }
    void remember(const std::string &) { std::abort(); }
    bool inUse() const { std::abort(); }
    bool choose(const std::string &) { std::abort(); }
};
#define CoreInputs NoInputs
#include "../macos/menu/runtime.hpp"
#undef CoreInputs
// Link no RTC binaries. There must never be a live engine to destroy here.
void agora::rtc::IRtcEngine::release(void (*)()) { std::abort(); }

int main() {
    Pair p(std::string(32, 'a'), "synthetic", 15, 16);
    Runtime runtime;
    runtime.start(p, {false, {640, 360, 5}});
    assert(runtime.enabled && displayCalls == 0);
    runtime.pause();
    runtime.start(p, {true, {}});
    assert(!runtime.enabled && runtime.issue == Issue::permission && displayCalls > 0);
    displayCalls = 0;
    runtime.start(p, {false, {}});
    assert(runtime.enabled && displayCalls == 0);
    runtime.pause();

    std::vector<uint8_t> pixels(1280 * 720 * 4);
    std::mt19937 rng(912);
    for (auto &v : pixels) v = uint8_t(rng());
    for (auto cfg : {VideoConfig{}, VideoConfig{640, 480, 7}, VideoConfig{1280, 720, 15}}) {
        auto frame = encodeRGBA(pixels.data(), 1280, 720, 1280 * 4, {}, cfg);
        assert(frame.size.width == cfg.width && frame.size.height == cfg.width * 9 / 16);
        const size_t cap = cfg.width == 1280 ? 300 * 1024 : 128 * 1024;
        assert(frame.bytes.size() > 0 && frame.bytes.size() <= cap);
        if (frame.bytes.size() > 128 * 1024)
            assert(!jpegLength(frame.bytes.data(), frame.bytes.size())); // legacy receiver stays strict
        auto data = CFDataCreate(nullptr, frame.bytes.data(), frame.bytes.size());
        auto src = CGImageSourceCreateWithData(data, nullptr);
        assert(src);
        auto img = CGImageSourceCreateImageAtIndex(src, 0, nullptr);
        assert(img && CGImageGetWidth(img) == size_t(frame.size.width) &&
               CGImageGetHeight(img) == size_t(frame.size.height));
        CGImageRelease(img);
        CFRelease(src);
        CFRelease(data);
    }
    puts("PASS voice skips display access, denied screen mode stops, synthetic JPEG dimensions and byte limit");
}
