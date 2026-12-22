#pragma once
#include "../panel.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>

// A frame fits within this box; never stretch, crop, or enlarge a small source.
struct VideoConfig {
    int width = PREVIEW_WIDTH, height = PREVIEW_HEIGHT, fps = 3;
    bool valid() const {
        return width >= 64 && width <= 1280 && height >= 64 && height <= 1280 &&
               !(width % 2) && !(height % 2) && width * height <= 1280 * 720 &&
               fps >= 1 && fps <= 15;
    }
    bool validForCoreS3() const {
        return valid() && width <= PREVIEW_WIDTH && height <= PREVIEW_HEIGHT;
    }
    size_t jpegBudget() const {
        // CoreS3 retains its fixed 128 KiB buffer. At most 300 KiB for 720p.
        return std::max<size_t>(128 * 1024, size_t(width) * height / 3);
    }
    std::chrono::microseconds interval() const {
        return std::chrono::microseconds((1000000 + fps - 1) / fps);
    }
    int bitrate() const {
        // Scale the sender budget from the known 350 kbps CoreS3 configuration.
        return int(std::clamp<int64_t>(350LL * width * height * fps /
                     (PREVIEW_WIDTH * PREVIEW_HEIGHT * 3), 100, 6500));
    }
};

inline bool fitsPanel(int w, int h, VideoConfig box = {}) {
    return w > 0 && h > 0 && w <= box.width && h <= box.height;
}

// The encoded-frame callback can include a few bytes beyond the JPEG EOI.
// This is a framing check only. Always validate the image dimensions before decoding.
inline size_t jpegLength(const uint8_t *data, size_t bytes, size_t budget = 128 * 1024) {
    if (!data || bytes < 4 || bytes > budget + 16 || data[0] != 0xff || data[1] != 0xd8)
        return 0;
    for (size_t n = bytes; n >= 4 && bytes - n <= 16; --n)
        if (data[n-2] == 0xff && data[n-1] == 0xd9)
            return n;
    return 0;
}

struct PreviewSize { int width, height; };

// The SDK may align the captured frame beyond the requested box (e.g. 328x184).
inline PreviewSize previewSize(int w, int h, PreviewSize source = {}, VideoConfig box = {}) {
    if (!box.valid() || w < 2 || h < 2 || w > 16384 || h > 16384)
        return {};
    // The SDK rounds capture dimensions to codec boundaries (3024x1964 -> 640x412).
    // Restore the source aspect only for small rounding errors, not on stale resize data.
    if (w >= box.width && h >= box.height &&
        source.width >= box.width && source.height >= box.height &&
        std::abs(double(w) * source.height / (double(h) * source.width) - 1.0) <= 0.015) {
        w = source.width;
        h = source.height;
    }
    double ratio = std::min({1.0, double(box.width) / w, double(box.height) / h});
    auto even = [ratio](int v) { return std::max(2, int(std::lround(v * ratio / 2)) * 2); };
    return {even(w), even(h)};
}

struct ScreenTarget {
    bool display = false;
    uint32_t id = 0;
    bool mainOnly = false;
    bool enabled() const { return id != 0; }

    // Pin the launch-time main display; never move the capture to another screen.
    static ScreenTarget mainDisplay(uint32_t id) {
        if (!id || id == UINT32_MAX)
            throw std::invalid_argument("No active main display");
        return {true, id, true};
    }
    bool validForMain(uint32_t current) const { return !mainOnly || current == id; }

    static ScreenTarget parse(std::string_view flag, std::string_view value) {
        if (flag != "--jpeg-window" && flag != "--jpeg-display")
            throw std::invalid_argument("Expected --jpeg-window or --jpeg-display");
        uint32_t number = 0;
        const auto end = value.data() + value.size();
        auto r = std::from_chars(value.data(), end, number);
        if (r.ec != std::errc{} || r.ptr != end || !number || number == UINT32_MAX)
            throw std::invalid_argument("Specify a single decimal window or display ID");
        return {flag == "--jpeg-display", number};
    }
};
