#pragma once
#include "image.hpp"
#include <atomic>
#include <cstdio>
#include <mutex>

// Only the latest completed JPEG crosses threads. Never push back into RTC from a callback.
class ScreenFrames final : public agora::media::IVideoFrameObserver {
    std::mutex lock;
    Jpeg latest;
    std::atomic<bool> reported{false};

  public:
    const VideoConfig video;
    explicit ScreenFrames(VideoConfig cfg) : video(cfg) {
        if (!video.valid()) throw std::invalid_argument("Invalid screen configuration");
    }
    std::atomic<bool> enabled{false}, invalid{false};
    std::atomic<PreviewSize> sourceSize{PreviewSize{}};
    Jpeg take() {
        std::lock_guard<std::mutex> guard(lock);
        Jpeg out;
        std::swap(out, latest);
        return out;
    }
    uint32_t getObservedFramePosition() override { return agora::media::base::POSITION_POST_CAPTURER; }
    agora::media::base::VIDEO_PIXEL_FORMAT getVideoFormatPreference() override {
        return agora::media::base::VIDEO_PIXEL_RGBA;
    }
    bool onCaptureVideoFrame(agora::rtc::VIDEO_SOURCE_TYPE source, VideoFrame &f) override {
        if (source != agora::rtc::VIDEO_SOURCE_SCREEN || !enabled)
            return true;
        if (!reported.exchange(true)) {
            printf("capture %dx%d format=%d stride=%d rotation=%d\n",
                   f.width, f.height, int(f.type), f.yStride, f.rotation);
        }
        if (f.type != agora::media::base::VIDEO_PIXEL_RGBA || f.rotation || !f.yBuffer ||
            f.width <= 0 || f.height <= 0 || f.width > 16384 || f.height > 16384) {
            invalid = true;
            return true;
        }
        const int row = f.width * 4;
        const int stride = f.yStride == row * f.height ? row : f.yStride;
        Jpeg frame;
        try {
            frame = encodeRGBA(f.yBuffer, f.width, f.height, stride, sourceSize.load(), video);
        } catch (const std::bad_alloc &) {
            invalid = true;
            return true;
        }
        if (frame.bytes.empty()) {
            invalid = true;
            return true;
        }
        std::lock_guard<std::mutex> guard(lock);
        latest = std::move(frame);
        return true;
    }
    bool onPreEncodeVideoFrame(agora::rtc::VIDEO_SOURCE_TYPE, VideoFrame &) override { return true; }
    bool onMediaPlayerVideoFrame(VideoFrame &, int) override { return true; }
    bool onRenderVideoFrame(const char *, agora::rtc::uid_t, VideoFrame &) override { return true; }
    bool onTranscodedVideoFrame(VideoFrame &) override { return true; }
};
