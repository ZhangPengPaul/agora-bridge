#pragma once
#include "../image.hpp"
#include <atomic>
#include <mutex>
#include <utility>

// ScreenCaptureKit may deliver a previously queued sample after the new filter
// is live. Display time is in host ticks. Resolution alone cannot identify it.
inline bool validDisplayFrame(uint64_t applied, uint64_t captured, size_t w, size_t h,
                              size_t expectedWidth, size_t expectedHeight) {
    return captured && captured >= applied && w == expectedWidth && h == expectedHeight;
}

// One asynchronous producer, one RTC consumer. Never lock during encoding.
class DesktopFrame {
    std::mutex lock;
    Jpeg latest;
    std::chrono::steady_clock::time_point stored{};
    std::atomic<uint64_t> generation{0};

  public:
    uint64_t reset() {
        std::lock_guard<std::mutex> guard(lock);
        latest = {};
        return ++generation;
    }
    bool current(uint64_t token) const { return generation == token; }
    void discard() {
        std::lock_guard<std::mutex> guard(lock);
        latest = {};
    }
    void put(uint64_t token, Jpeg frame) {
        std::lock_guard<std::mutex> guard(lock);
        if (!current(token)) return;
        latest = std::move(frame);
        stored = std::chrono::steady_clock::now();
    }
    Jpeg take() {
        std::lock_guard<std::mutex> guard(lock);
        if (std::chrono::steady_clock::now() - stored > std::chrono::milliseconds(1500))
            latest = {};
        return std::exchange(latest, {});
    }
};
