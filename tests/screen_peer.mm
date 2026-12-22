// Test-only RTC receiver. Owns the sole, non-sensitive window used by the publisher.
#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreorder-ctor"
#include <AgoraRtcKit/IAgoraRtcEngine.h>
#include <AgoraRtcKit/IAgoraMediaEngine.h>
#pragma clang diagnostic pop
#include "../macos/pair.hpp"
#include "../macos/screen.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>

namespace rtc = agora::rtc;
namespace media = agora::media;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

@interface PatternView : NSView
@property BOOL swap;
@end
@implementation PatternView
- (void)drawRect:(NSRect)dirtyRect {
    NSRect rect = self.bounds;
    rect.size.width /= 2;
    [(self.swap ? NSColor.blueColor : NSColor.redColor) setFill];
    NSRectFill(rect);
    rect.origin.x = rect.size.width;
    [(self.swap ? NSColor.redColor : NSColor.blueColor) setFill];
    NSRectFill(rect);
}
@end

// The negotiated codec tag alone is insufficient. Decode the actual bytes without writing images.
static int pattern(const uint8_t *data, size_t length, int &w, int &h) {
    if (!length)
        return 0;
    auto bytes = CFDataCreateWithBytesNoCopy(nullptr, data, length, kCFAllocatorNull);
    auto src = CGImageSourceCreateWithData(bytes, nullptr);
    CFRelease(bytes);
    if (!src)
        return 0;
    auto props = CGImageSourceCopyPropertiesAtIndex(src, 0, nullptr);
    if (props) {
        auto width = static_cast<CFNumberRef>(CFDictionaryGetValue(props, kCGImagePropertyPixelWidth));
        auto height = static_cast<CFNumberRef>(CFDictionaryGetValue(props, kCGImagePropertyPixelHeight));
        if (width && height) {
            CFNumberGetValue(width, kCFNumberIntType, &w);
            CFNumberGetValue(height, kCFNumberIntType, &h);
        }
        CFRelease(props);
    }
    auto image = fitsPanel(w, h) ? CGImageSourceCreateImageAtIndex(src, 0, nullptr) : nullptr;
    CFRelease(src);
    if (!image)
        return 0;
    uint8_t rgba[32 * 16 * 4]{};
    auto color = CGColorSpaceCreateDeviceRGB();
    auto ctx = CGBitmapContextCreate(rgba, 32, 16, 8, 32 * 4, color,
                                     kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(color);
    if (!ctx) {
        CGImageRelease(image);
        return 0;
    }
    CGContextDrawImage(ctx, CGRectMake(0, 0, 32, 16), image);
    CGContextRelease(ctx);
    CGImageRelease(image);
    auto redMinusBlue = [&](int x) {
        size_t i = (8 * 32 + x) * 4;
        return int(rgba[i]) - int(rgba[i + 2]);
    };
    int l = redMinusBlue(8), r = redMinusBlue(24);
    return (l > 100 && r < -100) ? 1 : (l < -100 && r > 100) ? 2 : 0;
}

struct Viewer final : rtc::IRtcEngineEventHandler, media::IVideoEncodedFrameObserver {
    Pair &pair;
    rtc::IRtcEngine *engine = nullptr;
    media::IMediaEngine *m = nullptr;
    rtc::track_id_t track = rtc::INVALID_TRACK_ID;
    uint32_t sample = 0;
    const PreviewSize expected;
    std::atomic<bool> joined{false}, failed{false};
    std::mutex lock;
    unsigned received = 0, good = 0, phases = 0;
    size_t total = 0;
    unsigned shapes = 0;
    Viewer(Pair &p, PreviewSize size) : pair(p), expected(size) {}
    ~Viewer() {
        if (m) {
            m->registerVideoEncodedFrameObserver(nullptr);
            if (track != rtc::INVALID_TRACK_ID)
                m->destroyCustomAudioTrack(track);
            m->release();
        }
        if (engine) {
            engine->leaveChannel();
            rtc::IRtcEngine::release(nullptr);
        }
    }
    void onError(int code, const char *) override {
        printf("viewer error=%d\n", code);
        failed = true;
    }
    void onJoinChannelSuccess(const char *, rtc::uid_t uid, int) override {
        if (uid != pair.board)
            failed = true;
        joined = true;
    }
    void onUserJoined(rtc::uid_t uid, int) override {
        if (uid != pair.mac)
            failed = true;
        else
            puts("publisher online");
    }
    void onRemoteVideoStateChanged(rtc::uid_t uid, rtc::REMOTE_VIDEO_STATE state,
                                   rtc::REMOTE_VIDEO_STATE_REASON reason, int) override {
        if (uid == pair.mac)
            printf("remote video state=%d reason=%d\n", int(state), int(reason));
    }
    bool onEncodedVideoFrameReceived(const char *channel, rtc::uid_t uid, const uint8_t *data, size_t len,
                                     const rtc::EncodedVideoFrameInfo &info) override {
        if (uid != pair.mac || !channel || channel != pair.room || failed)
            return false;
        std::lock_guard<std::mutex> guard(lock);
        int w = 0, h = 0;
        const size_t jpeg = jpegLength(data, len);
        int phase = pattern(data, jpeg, w, h);
        if (received++ < 4 || (phase && !(phases & phase)))
            printf("remote codec=%d sdk=%dx%d jpeg=%dx%d bytes=%zu suffix=%zu pattern=%d\n",
                   int(info.codecType), info.width, info.height, w, h, jpeg, len-jpeg, phase);
        bool match = w == expected.width && h == expected.height;
        if (!expected.width) {
            if (w == 320 && h == 180) {
                shapes |= 1;
                match = true;
            } else if (w == 64 && h == 36) {
                shapes |= 2;
                match = true;
            }
        }
        if (info.codecType == rtc::VIDEO_CODEC_GENERIC_JPEG && phase && match) {
            ++good;
            phases |= phase;
            total += jpeg;
        }
        return true;
    }
    bool start() {
        rtc::RtcEngineContext ctx;
        ctx.appId = pair.app.c_str();
        ctx.eventHandler = this;
        ctx.channelProfile = agora::CHANNEL_PROFILE_COMMUNICATION;
        ctx.logConfig.level = agora::commons::LOG_LEVEL::LOG_LEVEL_NONE;
        engine = createAgoraRtcEngine();
        if (!engine || engine->initialize(ctx) ||
            engine->queryInterface(rtc::AGORA_IID_MEDIA_ENGINE, reinterpret_cast<void **>(&m)) || !m ||
            engine->enableVideo() || engine->enableLocalVideo(false) || engine->enableLocalAudio(false) ||
            m->registerVideoEncodedFrameObserver(this) || engine->setSubscribeVideoAllowlist(&pair.mac, 1))
            return false;
        rtc::VideoSubscriptionOptions sub;
        sub.encodedFrameOnly = true;
        if (engine->setRemoteVideoSubscriptionOptions(pair.mac, sub))
            return false;
        rtc::AudioTrackConfig audio;
        audio.enableLocalPlayback = false;
        audio.enableAudioProcessing = false;
        track = m->createCustomAudioTrack(rtc::AUDIO_TRACK_DIRECT, audio);
        if (track == rtc::INVALID_TRACK_ID)
            return false;
        rtc::ChannelMediaOptions opt;
        opt.channelProfile = agora::CHANNEL_PROFILE_COMMUNICATION;
        opt.clientRoleType = rtc::CLIENT_ROLE_BROADCASTER;
        opt.publishMicrophoneTrack = false;
        opt.publishCameraTrack = false;
        opt.publishScreenTrack = false;
        opt.publishCustomAudioTrack = true;
        opt.publishCustomAudioTrackId = track;
        opt.autoSubscribeAudio = false;
        opt.autoSubscribeVideo = false;
        // The synthetic viewer has no board credential; never substitute the Mac's.
        if (pair.rtcToken()) return false;
        return engine->joinChannel(nullptr, pair.room.c_str(), pair.board, opt) == 0;
    }
    // 10 ms synthetic PCM blocks, never use the Mac microphone or speakers.
    void tone() {
        int16_t buf[160];
        for (auto &v : buf)
            v = int16_t(2100 * std::sin(6.283185307 * sample++ * 733 / 16000));
        media::IAudioFrameObserverBase::AudioFrame audio;
        audio.samplesPerSec = 16000;
        audio.samplesPerChannel = 160;
        audio.channels = 1;
        audio.buffer = buf;
        if (m->pushAudioFrame(&audio, track) != 0)
            failed = true;
    }
    bool result() {
        std::lock_guard<std::mutex> guard(lock);
        printf("viewer frames=%u matched=%u phases=%u jpeg_bytes=%zu\n", received, good, phases, total);
        if (!expected.width)
            printf("viewer shape mask=%u (3=both)\n", shapes);
        return !failed && received == good && good >= 4 && phases == 3 && (expected.width || shapes == 3);
    }
};

int main(int argc, char **argv) try {
    if (argc != 3)
        return 2;
    const bool retina = std::string_view(argv[2]) == "retina";
    setbuf(stdout, nullptr);
    umask(0077);
    @autoreleasepool {
        if (std::string_view(argv[2]) == "board-control") {
            Pair pair(argv[1]);
            Viewer viewer(pair, {});
            if (!viewer.start())
                return 2;
            auto start = Clock::now();
            bool ready = false;
            while (!viewer.failed && Clock::now() - start < 17s) {
                if (!ready && viewer.joined) {
                    puts("viewer ready");
                    ready = true;
                }
                CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
            }
            return viewer.result() ? 0 : 1;
        }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [NSApp finishLaunching];
        NSRect rect = retina ? NSMakeRect(0, 0, 756, 491) : NSMakeRect(0, 0, 640, 360);
        auto window = [[NSWindow alloc] initWithContentRect:rect styleMask:NSWindowStyleMaskBorderless
                                                    backing:NSBackingStoreBuffered defer:NO];
        auto view = [[PatternView alloc] initWithFrame:rect];
        window.contentView = view;
        window.title = @"CoreS3 RTC JPEG test";
        [window center];
        [window orderFrontRegardless];
        [window display];
        Pair pair(argv[1]);
        Viewer viewer(pair, retina ? PreviewSize{320,208} : PreviewSize{320,180});
        if (!viewer.start()) {
            puts("viewer initialization failed");
            return 2;
        }
        auto start = Clock::now();
        auto nextAudio = start;
        bool ready = false;
        while (!viewer.failed && Clock::now() - start < 17s) {
            @autoreleasepool {
                if (!ready && viewer.joined) {
                    printf("window=%ld\n", (long)window.windowNumber);
                    ready = true;
                }
                auto now = Clock::now();
                if (ready && now >= nextAudio) {
                    viewer.tone();
                    nextAudio = std::max(nextAudio + 10ms, now);
                }
                bool phase = ((now-start) / 750ms) % 2;
                if (view.swap != phase) {
                    view.swap = phase;
                    [view setNeedsDisplay:YES];
                }
                auto event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                untilDate:[NSDate dateWithTimeIntervalSinceNow:0.005]
                                                   inMode:NSDefaultRunLoopMode dequeue:YES];
                if (event)
                    [NSApp sendEvent:event];
                [NSApp updateWindows];
            }
        }
        [window orderOut:nil];
        return viewer.result() ? 0 : 1;
    }
} catch (const std::exception &e) {
    fprintf(stderr, "viewer: %s\n", e.what());
    return 2;
}
