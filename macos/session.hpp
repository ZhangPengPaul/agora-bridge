#pragma once
#include "sink.hpp"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreorder-ctor"
#include <AgoraRtcKit/IAgoraRtcEngine.h>
#include <AgoraRtcKit/IAgoraMediaEngine.h>
#pragma clang diagnostic pop
#include "pair.hpp"
#include "jpeg.hpp"
#include <CoreGraphics/CoreGraphics.h>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <dlfcn.h>
#include <thread>
namespace rtc = agora::rtc;
namespace media = agora::media;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
static volatile std::sig_atomic_t interrupted = 0;

static bool sessionUnlocked() {
    auto session = CGSessionCopyCurrentDictionary();
    if (!session)
        return false;
    bool locked = CFDictionaryGetValue(session, CFSTR("CGSSessionScreenIsLocked")) == kCFBooleanTrue;
    CFRelease(session);
    return !locked;
}

// CLI: metadata for the selected source only.
static int ownerOf(ScreenTarget target, ScreenFrames &screen) {
    if (!CGPreflightScreenCaptureAccess() || !sessionUnlocked())
        return 0;
    if (target.display) {
        if (!target.validForMain(CGMainDisplayID()) || !CGDisplayIsActive(target.id) ||
            CGDisplayIsAsleep(target.id))
            return 0;
        auto mode = CGDisplayCopyDisplayMode(target.id);
        if (!mode)
            return 0;
        screen.sourceSize = PreviewSize{int(CGDisplayModeGetPixelWidth(mode)),
                                        int(CGDisplayModeGetPixelHeight(mode))};
        CGDisplayModeRelease(mode);
        return 1;
    }
    auto list = CGWindowListCopyWindowInfo(kCGWindowListOptionIncludingWindow, target.id);
    if (!list)
        return 0;
    int pid = 0;
    if (CFArrayGetCount(list) == 1) {
        auto entry = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, 0));
        auto rect = static_cast<CFDictionaryRef>(CFDictionaryGetValue(entry, kCGWindowBounds));
        CGRect bounds{};
        if (rect && CGRectMakeWithDictionaryRepresentation(rect, &bounds))
            screen.sourceSize = PreviewSize{int(bounds.size.width), int(bounds.size.height)};
        auto owner = static_cast<CFNumberRef>(CFDictionaryGetValue(entry, kCGWindowOwnerPID));
        if (owner && CFDictionaryGetValue(entry, kCGWindowIsOnscreen) == kCFBooleanTrue)
            CFNumberGetValue(owner, kCFNumberIntType, &pid);
    }
    CFRelease(list);
    return pid;
}

// No camera, screen, or microphone capture. Both large and small test frames go through
// the same JPEG encoder and RTC encoded video track as the screen bridge.
static Jpeg probePattern(unsigned index) {
    int w = index % 12 < 9 ? 320 : 64;
    int h = w == 320 ? 180 : 36;
    std::vector<uint8_t> rgba(w * h * 4, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            auto p = rgba.data() + 4 * (y * w + x);
            bool red = (x < w / 2) != ((index / 3) % 2 == 0);
            p[red ? 0 : 2] = 255;
            p[3] = 255;
        }
    }
    return encodeRGBA(rgba.data(), w, h, w * 4);
}

enum class VideoInput { sdk, probe, desktop };

class Session : public rtc::IRtcEngineEventHandler, public media::IAudioFrameObserver {
    Pair &pair;
    AudioPipe &pipe;
    rtc::IRtcEngine *engine = nullptr;
    media::IMediaEngine *mediaEngine = nullptr;
    bool registered = false, requested = false;
    const ScreenTarget target;
    const bool boardProbe, desktop;
    bool sendingVideo() const { return desktop || boardProbe || target.enabled(); }
    int markerStream = -1;
    int owner = 0;
    bool capturing = false, observing = false;
    ScreenFrames screen;
    rtc::video_track_id_t videoTrack = 0;
    unsigned sent = 0;
    PreviewSize lastSize{};
    Clock::time_point nextFrame{};
    Clock::time_point firstCapture{}, nextCheck{};
    std::atomic<bool> closing{false};
    static void check(int rc, const char *name) {
        if (rc != 0)
            throw std::runtime_error(std::string(name) + " failed " + std::to_string(rc));
    }
    void joinedAs(rtc::uid_t uid) {
        if (uid != pair.mac) {
            unpaired = true;
            failed = true;
            return;
        }
        pipe.connected(true);
        connected = true;
        puts(sendingVideo() ? "RTC joined; awaiting paired viewer" : "RTC joined (receive only)");
    }

  public:
    std::atomic<bool> connected{false}, seen{false}, failed{false};
    std::atomic<unsigned> wrongFormat{0};
    std::atomic<bool> online{false}, unpaired{false}, captureStopped{false}, tokenSoon{false};
    std::atomic<int> rtcError{0};
    bool sourceAvailable() { return !target.enabled() || ownerOf(target, screen) != 0; }
    PreviewSize frameSize() const { return lastSize; }
    unsigned jpegCount() const { return sent; }
    Session(Pair &p, AudioPipe &b, ScreenTarget t, VideoInput input, VideoConfig video = {})
        : pair(p), pipe(b), target(t), boardProbe(input == VideoInput::probe),
          desktop(input == VideoInput::desktop), screen(video) {}
    ~Session() {
        closing = true;
        pipe.connected(false);
        screen.enabled = false;
        if (capturing) {
            rtc::ChannelMediaOptions opt;
            opt.publishEncodedVideoTrack = false;
            engine->updateChannelMediaOptions(opt);
            if (target.enabled()) {
                engine->stopPreview(rtc::VIDEO_SOURCE_SCREEN);
                engine->stopScreenCapture();
            }
        }
        if (observing)
            mediaEngine->registerVideoFrameObserver(nullptr);
        if (videoTrack)
            engine->destroyCustomEncodedVideoTrack(videoTrack);
        if (requested)
            engine->leaveChannel();
        if (registered)
            mediaEngine->registerAudioFrameObserver(nullptr);
        if (mediaEngine)
            mediaEngine->release();
        if (engine)
            rtc::IRtcEngine::release(nullptr);
    }
    void start() {
        if (target.enabled()) {
            owner = ownerOf(target, screen);
            if (!owner)
                throw std::runtime_error("Screen recording permission, unlocked display and visible target required");
            // Leave this ObjC framework loaded through SDK shutdown; don't touch it in audio-only mode.
            static auto *plugin = dlopen("@rpath/AgoraScreenCaptureExtension.framework/AgoraScreenCaptureExtension",
                        RTLD_NOW | RTLD_LOCAL);
            if (!plugin)
                throw std::runtime_error("Cannot load AgoraScreenCaptureExtension; rebuild the Mac bridge");
        }
        engine = createAgoraRtcEngine();
        if (!engine)
            throw std::runtime_error("RTC unavailable");
        rtc::RtcEngineContext ctx;
        ctx.appId = pair.app.c_str();
        ctx.eventHandler = this;
        ctx.channelProfile = agora::CHANNEL_PROFILE_COMMUNICATION;
        ctx.logConfig.level = agora::commons::LOG_LEVEL::LOG_LEVEL_NONE;
        check(engine->initialize(ctx), "initialize");
        if (sendingVideo()) {
            check(engine->enableVideo(), "enable video");
            check(engine->enableLocalVideo(false), "disable camera");
        }
        check(engine->queryInterface(rtc::AGORA_IID_MEDIA_ENGINE, reinterpret_cast<void **>(&mediaEngine)),
              "media engine");
        if (sendingVideo()) {
            if (target.enabled()) {
                check(mediaEngine->registerVideoFrameObserver(&screen), "screen observer");
                observing = true;
            }
            rtc::SenderOptions opts;
            opts.codecType = rtc::VIDEO_CODEC_GENERIC_JPEG;
            opts.targetBitrate = screen.video.bitrate();
            videoTrack = engine->createCustomEncodedVideoTrack(opts);
            if (videoTrack == rtc::INVALID_TRACK_ID || !videoTrack) {
                videoTrack = 0;
                throw std::runtime_error("Cannot create JPEG video track");
            }
        }
        check(engine->enableLocalAudio(false), "disable capture");
        check(mediaEngine->setExternalAudioSink(true, 48000, 1), "external sink");
        check(engine->setPlaybackAudioFrameBeforeMixingParameters(48000, 1, 480), "pre-mix format");
        check(mediaEngine->registerAudioFrameObserver(this), "observer");
        registered = true;
        check(engine->setSubscribeAudioAllowlist(&pair.board, 1), "allowlist");
        rtc::ChannelMediaOptions opt;
        opt.channelProfile = agora::CHANNEL_PROFILE_COMMUNICATION;
        opt.clientRoleType = rtc::CLIENT_ROLE_BROADCASTER;
        opt.publishMicrophoneTrack = false;
        opt.publishCameraTrack = false;
        opt.publishScreenTrack = false;
        opt.publishEncodedVideoTrack = false;
        opt.publishScreenCaptureAudio = false;
        opt.autoSubscribeAudio = false;
        opt.autoSubscribeVideo = false;
        const int rc = engine->joinChannel(pair.rtcToken(), pair.room.c_str(), pair.mac, opt);
        if (rc == -110 || rc == -109 || rc == -115 || rc == 110 || rc == 109 || rc == 115) {
            onError(rc < 0 ? -rc : rc, nullptr);
            return;
        }
        check(rc, "join");
        requested = true;
    }
    // Run all screen SDK control calls on the caller thread, not an RTC callback.
    bool wantsDesktopFrame() const {
        return desktop && online && connected && !failed && !captureStopped && Clock::now() >= nextFrame;
    }
    void tickScreen(Jpeg supplied = {}) {
        if (!sendingVideo() || !online || !connected || failed)
            return;
        if (desktop && (supplied.bytes.empty() || captureStopped)) return;
        const auto &video = screen.video;
        auto now = Clock::now();
        if (target.enabled() && now >= nextCheck) {
            nextCheck = now + 250ms;
            if (ownerOf(target, screen) != owner)
                throw std::runtime_error("Selected source no longer available");
        }
        if (screen.invalid)
            throw std::runtime_error("Bad screen pixel format or JPEG encoding error");
        if (!capturing) {
            if (target.enabled()) {
                // Preserve CoreS3's 2x capture; avoid 4x pixel cost for large targets.
                const int scale = video.width * video.height <= 640 * 480 ? 2 : 1;
                rtc::ScreenCaptureParameters params(video.width * scale, video.height * scale, video.fps, 0);
                params.captureAudio = false;
                params.captureMouseCursor = target.display;
                rtc::Rectangle all{};
                check(target.display ? engine->startScreenCaptureByDisplayId(target.id, all, params)
                                     : engine->startScreenCaptureByWindowId(target.id, all, params),
                      "start screen capture");
            }
            capturing = true;
            firstCapture = now;
            if (failed || !connected || interrupted)
                return;
            rtc::ChannelMediaOptions opt;
            opt.publishCameraTrack = false;
            opt.publishMicrophoneTrack = false;
            opt.publishScreenCaptureAudio = false;
            // In 4.7.0 the normal screen track negotiated H.264 even when requesting JPEG.
            // Keep it local and publish only the encoded track (one video stream per connection).
            opt.publishScreenTrack = false;
            opt.publishEncodedVideoTrack = true;
            opt.customVideoTrackId = videoTrack;
            if (target.enabled()) {
                screen.enabled = true;
                check(engine->startPreview(rtc::VIDEO_SOURCE_SCREEN), "activate screen callback");
            }
            check(engine->updateChannelMediaOptions(opt), "publish screen");
            if (boardProbe) {
                rtc::DataStreamConfig cfg;
                cfg.syncWithAudio = false;
                cfg.ordered = false;
                check(engine->createDataStream(&markerStream, cfg), "probe data stream");
            }
            printf("Screen publication requested: %s, codec=20, box=%dx%d fps=%d\n",
                   boardProbe ? "synthetic" : (desktop || target.display ? "display" : "window"),
                   video.width, video.height, video.fps);
        }
        if (!desktop && !sent && now - firstCapture > 10s)
            throw std::runtime_error("No JPEG within 10s");
        if (now < nextFrame)
            return;
        auto jpeg = desktop ? std::move(supplied) : (boardProbe ? probePattern(sent) : screen.take());
        if (jpeg.bytes.empty() || failed || !online || !connected || interrupted)
            return;
        rtc::EncodedVideoFrameInfo info;
        info.codecType = rtc::VIDEO_CODEC_GENERIC_JPEG;
        info.frameType = rtc::VIDEO_FRAME_TYPE_KEY_FRAME;
        info.width = jpeg.size.width;
        info.height = jpeg.size.height;
        info.framesPerSecond = video.fps;
        info.captureTimeMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        check(mediaEngine->pushEncodedVideoImage(jpeg.bytes.data(), jpeg.bytes.size(), info, videoTrack),
              "push JPEG");
        lastSize = jpeg.size;
        nextFrame = now + video.interval();
        if (++sent == 1 || sent % 10 == 0)
            printf("JPEG pushed=%u size=%dx%d bytes=%zu\n", sent, info.width, info.height, jpeg.bytes.size());
        if (boardProbe && sent % 6 == 1) {
            // Positive control for the RTC connection, never an image transport.
            constexpr char marker[] = "CoreS3 JPEG probe v1";
            check(engine->sendStreamMessage(markerStream, marker, sizeof(marker)-1), "probe marker");
            puts("probe marker sent");
        }
    }
    void onRtcStats(const rtc::RtcStats &stats) override {
        if (boardProbe && !closing)
            printf("probe video_kbps=%u video_bytes=%u\n", stats.txVideoKBitRate, stats.txVideoBytes);
    }
    void onLocalVideoStateChanged(rtc::VIDEO_SOURCE_TYPE source, rtc::LOCAL_VIDEO_STREAM_STATE state,
                                  rtc::LOCAL_VIDEO_STREAM_REASON reason) override {
        if (!target.enabled() || closing || source != rtc::VIDEO_SOURCE_SCREEN)
            return;
        printf("screen state=%d reason=%d\n", int(state), int(reason));
        if (state == rtc::LOCAL_VIDEO_STREAM_STATE_FAILED ||
            state == rtc::LOCAL_VIDEO_STREAM_STATE_STOPPED ||
            reason == rtc::LOCAL_VIDEO_STREAM_REASON_SCREEN_CAPTURE_AUTO_FALLBACK ||
            reason == rtc::LOCAL_VIDEO_STREAM_REASON_SCREEN_CAPTURE_WINDOW_MINIMIZED) {
            captureStopped = true;
            failed = true;
        }
    }
    void onLocalVideoStats(rtc::VIDEO_SOURCE_TYPE source, const rtc::LocalVideoStats &s) override {
        if (!sendingVideo() || closing || source != rtc::VIDEO_SOURCE_CUSTOM || !s.encodedFrameCount)
            return;
        printf("screen codec=%d size=%dx%d frames=%d fps=%d kbps=%d\n", int(s.codecType),
               s.encodedFrameWidth, s.encodedFrameHeight, s.encodedFrameCount, s.sentFrameRate, s.encodedBitrate);
        if (s.codecType != rtc::VIDEO_CODEC_GENERIC_JPEG ||
            (s.encodedFrameWidth && !fitsPanel(s.encodedFrameWidth, s.encodedFrameHeight, screen.video))) {
            fputs("Unexpected codec or screen dimensions\n", stderr);
            if (desktop) captureStopped = true;
            else failed = true;
        }
    }
    // Drive the SDK external render clock. The mixed samples NEVER enter BlackHole.
    int drain() {
        int16_t ignored[480]{};
        AudioFrame f;
        f.buffer = ignored;
        f.samplesPerSec = 48000;
        f.samplesPerChannel = 480;
        f.channels = 1;
        return mediaEngine->pullAudioFrame(&f);
    }
    void onTokenPrivilegeWillExpire(const char *) override {
        tokenSoon = true;
        fputs("RTC token expiring; update the pairing. No automatic renewal.\n", stderr);
    }
    void onRequestToken() override { onError(109, nullptr); }
    void onError(int rc, const char *) override {
        rtcError = rc;
        fprintf(stderr, "RTC error=%d\n", rc);
        failed = true;
        pipe.connected(false);
    }
    void onJoinChannelSuccess(const char *, rtc::uid_t uid, int) override { joinedAs(uid); }
    void onRejoinChannelSuccess(const char *, rtc::uid_t uid, int) override { joinedAs(uid); }
    void onConnectionStateChanged(rtc::CONNECTION_STATE_TYPE state,
                                  rtc::CONNECTION_CHANGED_REASON_TYPE reason) override {
        if (reason == rtc::CONNECTION_CHANGED_INVALID_TOKEN || reason == rtc::CONNECTION_CHANGED_TOKEN_EXPIRED) {
            onError(reason == rtc::CONNECTION_CHANGED_INVALID_TOKEN ? 110 : 109, nullptr);
            return;
        }
        if (state != rtc::CONNECTION_STATE_CONNECTED) {
            online = false;
            connected = false;
            pipe.connected(false);
            if (sendingVideo() && seen)
                failed = true;
        }
        if (state == rtc::CONNECTION_STATE_FAILED)
            failed = true;
        printf("RTC state=%d reason=%d\n", int(state), int(reason));
    }
    void onUserJoined(rtc::uid_t uid, int) override {
        pipe.peer(uid, true);
        if (uid != pair.board) {
            unpaired = true;
            online = false;
            failed = true;
            fputs("Unpaired peer; stopped\n", stderr);
            return;
        }
        seen = true;
        online = true;
        puts("Paired device online");
    }
    void onUserOffline(rtc::uid_t uid, rtc::USER_OFFLINE_REASON_TYPE) override {
        pipe.peer(uid, false);
        if (uid == pair.board) {
            online = false;
            puts("Paired device offline");
            if (sendingVideo())
                failed = true;
        }
    }
    void onRemoteAudioStateChanged(rtc::uid_t uid, rtc::REMOTE_AUDIO_STATE state,
                                   rtc::REMOTE_AUDIO_STATE_REASON reason, int) override {
        if (uid == pair.board)
            printf("remote audio state=%d reason=%d\n", int(state), int(reason));
    }
    bool onPlaybackAudioFrameBeforeMixing(const char *channel, rtc::uid_t uid, AudioFrame &f) override {
        if (!connected || failed || !channel || pair.room != channel || uid != pair.board)
            return true;
        if (f.type != FRAME_TYPE_PCM16 || f.bytesPerSample != rtc::TWO_BYTES_PER_SAMPLE || f.channels != 1 ||
            f.samplesPerSec != 48000 || f.samplesPerChannel <= 0 || f.samplesPerChannel > 960 || !f.buffer) {
            if (wrongFormat++ == 0)
                fprintf(stderr, "Unexpected audio format rate=%d ch=%d samples=%d\n", f.samplesPerSec,
                        f.channels, f.samplesPerChannel);
        } else
            pipe.submit(uid, static_cast<int16_t *>(f.buffer), f.samplesPerChannel, f.samplesPerSec,
                        f.channels);
        return true;
    }
    int getObservedAudioFramePosition() override { return AUDIO_FRAME_POSITION_BEFORE_MIXING; }
    AudioParams getRecordAudioParams() override { return {}; }
    AudioParams getPlaybackAudioParams() override { return {}; }
    AudioParams getMixedAudioParams() override { return {}; }
    AudioParams getEarMonitoringAudioParams() override { return {}; }
    bool onRecordAudioFrame(const char *, AudioFrame &) override { return true; }
    bool onPlaybackAudioFrame(const char *, AudioFrame &) override { return true; }
    bool onMixedAudioFrame(const char *, AudioFrame &) override { return true; }
    bool onEarMonitoringAudioFrame(AudioFrame &) override { return true; }
};
