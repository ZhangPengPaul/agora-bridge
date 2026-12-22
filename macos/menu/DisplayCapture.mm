#import "DisplayCapture.h"
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include "desktop_frame.hpp"
#include <mach/mach_time.h>

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// Match the first normal, nontrivial window of the actual foreground process.
// No AX access, input tap, window title, app-specific layer ID or other-screen pixels.
CGDirectDisplayID foregroundDisplay(pid_t pid, const DisplayLayout &layout) {
    const auto flags = kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements;
    NSArray *windows = CFBridgingRelease(CGWindowListCopyWindowInfo(flags, kCGNullWindowID));
    for (NSDictionary *win in windows) {
        if ([win[(id)kCGWindowOwnerPID] intValue] != pid || [win[(id)kCGWindowLayer] intValue]) continue;
        NSNumber *alpha = win[(id)kCGWindowAlpha];
        if (alpha && alpha.doubleValue <= 0.01) continue;
        CGRect r{};
        NSDictionary *bounds = win[(id)kCGWindowBounds];
        if (!bounds || !CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)bounds, &r) ||
            r.size.width < 96 || r.size.height < 55 || r.size.width * r.size.height < 8000) continue;
        return dominantDisplay(r, layout);
    }
    return 0;
}

CGDirectDisplayID pointerDisplay(const DisplayLayout &layout) {
    auto event = CGEventCreate(nullptr);
    if (!event) return 0;
    const auto p = CGEventGetLocation(event);
    CFRelease(event);
    for (auto &d : layout) if (CGRectContainsPoint(d.bounds, p)) return d.id;
    return 0;
}

SCStreamConfiguration *settingsFor(SCContentFilter *filter, VideoConfig video) {
    const CGRect bounds = filter.contentRect;
    const double scale = filter.pointPixelScale;
    const int w = int(std::lround(bounds.size.width * scale));
    const int h = int(std::lround(bounds.size.height * scale));
    auto size = previewSize(w, h, {}, video);
    if (!size.width || !size.height) return nil;
    int oversample = video.width * video.height <= 640 * 480 &&
                     size.width * 2 <= w && size.height * 2 <= h ? 2 : 1;
    SCStreamConfiguration *config = [SCStreamConfiguration new];
    config.width = size.width * oversample;
    config.height = size.height * oversample;
    config.minimumFrameInterval = CMTimeMake(1, video.fps);
    config.queueDepth = 3;
    config.pixelFormat = kCVPixelFormatType_32BGRA;
    config.scalesToFit = YES;
    config.preservesAspectRatio = YES;
    config.showsCursor = YES;
    config.capturesAudio = NO;
    return config;
}
} // namespace

@interface BridgeDisplayCapture () <SCStreamDelegate, SCStreamOutput> {
    VideoConfig video;
    DesktopFrame frames;
    dispatch_queue_t worker;
    std::atomic<bool> trouble;

    // Main thread: policy, polling and immediate revocation.
    DisplayFollow policy;
    CGDirectDisplayID mainID;
    Clock::time_point nextPoll;
    uint64_t token;
    bool closed, polling;

    // Worker queue: one stream, one filter transaction, one outstanding snapshot.
    SCStream *stream;
    SCContentFilter *filter;
    SCStreamConfiguration *configuration;
    uint64_t live, operation, applied, photo;
    bool changing;
    Clock::time_point began, retryAt, lastGood, lastPhoto;
}
@end

@implementation BridgeDisplayCapture
- (instancetype)initWithVideo:(VideoConfig)box pinnedMain:(CGDirectDisplayID)pinned {
    if ((self = [super init])) {
        video = box;
        worker = dispatch_queue_create("local.agora-bridge.desktop", DISPATCH_QUEUE_SERIAL);
        mainID = pinned;
        policy.configure(mainID, {});
        token = frames.reset();
        trouble = false;
    }
    return self;
}
- (CGDirectDisplayID)selected { return policy.current(); }
- (BOOL)retrying { return trouble.load(); }
- (Jpeg)takeFrame { return frames.take(); }
- (void)allowOtherDisplays:(const DisplaySet &)extras {
    const auto before = policy.current();
    policy.configure(mainID, extras);
    if (policy.current() != before) token = frames.reset();
    nextPoll = {};
}
- (void)stop {
    if (closed) return;
    closed = true;
    frames.reset();
    dispatch_async(worker, ^{ [self detach]; });
}
- (void)poll {
    const auto now = Clock::now();
    if (closed || polling || now < nextPoll) return;
    nextPoll = now + 150ms;
    polling = true;
    auto app = policy.following() ? NSWorkspace.sharedWorkspace.frontmostApplication : nil;
    const pid_t pid = app && app.activationPolicy == NSApplicationActivationPolicyRegular &&
                      app.processIdentifier != getpid() ? app.processIdentifier : 0;
    const auto key = pid ? screenID(NSScreen.mainScreen) : 0;
    const auto selected = policy.current();
    const auto rev = token;
    dispatch_async(worker, ^{
        [self advance:selected revision:rev];
        CGDirectDisplayID window = 0, pointer = 0;
        if (pid && self->frames.current(rev)) {
            DisplayLayout layout;
            CGDirectDisplayID ids[32];
            uint32_t count = 0;
            if (CGGetActiveDisplayList(32, ids, &count) == kCGErrorSuccess) {
                for (unsigned i = 0; i < count; ++i)
                    if (!CGDisplayMirrorsDisplay(ids[i])) layout.push_back({ids[i], CGDisplayBounds(ids[i])});
                window = foregroundDisplay(pid, layout);
                pointer = pointerDisplay(layout);
            }
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            self->polling = false;
            if (self->closed || !self->frames.current(rev) || !self->policy.following()) return;
            const auto current = Clock::now();
            bool fresh = pid && current - now < 400ms &&
                         NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier == pid;
            self->policy.observe(fresh ? window : 0, key, pointer,
                                 std::chrono::duration_cast<std::chrono::milliseconds>(current.time_since_epoch()));
            if (self->policy.current() != selected) {
                self->token = self->frames.reset();
                self->nextPoll = {};
            }
        });
    });
}

// Below this line, operations run only on 'worker'. A slow or stopped stream
// never blocks the main run loop's 10 ms pullAudioFrame calls.
- (void)detach {
    ++operation;
    changing = false;
    live = photo = 0;
    filter = nil;
    configuration = nil;
    SCStream *old = stream;
    stream = nil;
    [old removeStreamOutput:self type:SCStreamOutputTypeScreen error:nil];
    [old stopCaptureWithCompletionHandler:nil];
}
- (void)failed {
    frames.discard();
    [self detach];
    trouble = true;
    retryAt = Clock::now() + 1s;
}
- (void)advance:(CGDirectDisplayID)display revision:(uint64_t)rev {
    const auto now = Clock::now();
    if (!frames.current(rev) || now < retryAt) return;
    if (changing) {
        if (now - began > 4s) [self failed];
        return;
    }
    if (!CGDisplayIsActive(display) || CGDisplayIsAsleep(display) || CGDisplayMirrorsDisplay(display)) {
        [self failed];
        return;
    }
    if (live != rev) {
        changing = true;
        began = now;
        live = photo = 0;
        const auto op = ++operation;
        [SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:YES
            completionHandler:^(SCShareableContent *content, NSError *error) {
                dispatch_async(self->worker, ^{
                    if (op != self->operation) return;
                    if (!self->frames.current(rev)) { self->changing = false; return; }
                    for (SCDisplay *d in content.displays) {
                        if (d.displayID == display) {
                            [self target:d revision:rev operation:op];
                            return;
                        }
                    }
                    [self failed]; // never fall back to another display
                });
            }];
        return;
    }
    if (now - lastGood > 5s) { [self failed]; return; }
    // SCK may go quiet on a static display. The boards expire pictures at 3 s.
    // Ask for fresh pixels, never re-label a cached JPEG as current.
    if (!photo && now - lastGood >= 900ms && now - lastPhoto >= 900ms) {
        const uint64_t requested = photo = mach_absolute_time();
        lastPhoto = now;
        [SCScreenshotManager captureSampleBufferWithFilter:filter configuration:configuration
            completionHandler:^(CMSampleBufferRef buffer, NSError *error) {
                if (buffer) CFRetain(buffer);
                dispatch_async(self->worker, ^{
                    if (self->photo == requested) {
                        self->photo = 0;
                        if (buffer && !error && self->live == rev && self->lastGood <= now)
                            [self consume:buffer at:requested];
                    }
                    if (buffer) CFRelease(buffer);
                });
            }];
    }
}
- (void)target:(SCDisplay *)display revision:(uint64_t)rev operation:(uint64_t)op {
    auto next = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
    next.includeMenuBar = YES;
    auto config = settingsFor(next, video);
    if (!config) { [self failed]; return; }
    void (^done)(NSError *) = ^(NSError *error) {
        const uint64_t boundary = mach_absolute_time();
        dispatch_async(self->worker, ^{
            if (op != self->operation) return;
            if (error) { [self failed]; return; }
            self->changing = false;
            if (!self->frames.current(rev)) return;
            self->filter = next;
            self->configuration = config;
            self->applied = boundary;
            self->live = rev;
            // A static target may have delivered its only complete frame before
            // the filter callback. Allow a fresh snapshot on the next poll.
            self->lastGood = Clock::now() - 900ms;
            self->lastPhoto = {};
        });
    };
    if (!stream) {
        stream = [[SCStream alloc] initWithFilter:next configuration:config delegate:self];
        if (![stream addStreamOutput:self type:SCStreamOutputTypeScreen sampleHandlerQueue:worker error:nil]) {
            [self failed];
            return;
        }
        [stream startCaptureWithCompletionHandler:done];
    } else {
        [stream updateContentFilter:next completionHandler:^(NSError *error) {
            dispatch_async(self->worker, ^{
                if (op != self->operation) return;
                if (error) { [self failed]; return; }
                [self->stream updateConfiguration:config completionHandler:done];
            });
        }];
    }
}
- (void)stream:(SCStream *)source didStopWithError:(NSError *)error {
    dispatch_async(worker, ^{ if (self->stream == source) [self failed]; });
}
- (void)stream:(SCStream *)source didOutputSampleBuffer:(CMSampleBufferRef)sample ofType:(SCStreamOutputType)type {
    if (source != stream || !live || type != SCStreamOutputTypeScreen || !CMSampleBufferIsValid(sample)) return;
    NSArray *items = (__bridge NSArray *)CMSampleBufferGetSampleAttachmentsArray(sample, false);
    NSDictionary *metadata = items.firstObject;
    NSNumber *status = metadata[SCStreamFrameInfoStatus];
    if (!status || status.integerValue != SCFrameStatusComplete) return;
    [self consume:sample at:[metadata[SCStreamFrameInfoDisplayTime] unsignedLongLongValue]];
}
- (void)consume:(CMSampleBufferRef)sample at:(uint64_t)timestamp {
    auto pb = CMSampleBufferGetImageBuffer(sample);
    if (!live || !frames.current(live) || !pb || CVPixelBufferGetPixelFormatType(pb) != kCVPixelFormatType_32BGRA)
        return;
    const size_t w = CVPixelBufferGetWidth(pb), h = CVPixelBufferGetHeight(pb);
    if (!validDisplayFrame(applied, timestamp, w, h, configuration.width, configuration.height)) return;
    if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) return;
    Jpeg result;
    try {
        result = encodeRGBA(static_cast<const uint8_t *>(CVPixelBufferGetBaseAddress(pb)), int(w), int(h),
                            int(CVPixelBufferGetBytesPerRow(pb)), {}, video, true);
    } catch (const std::bad_alloc &) {
        trouble = true;
    }
    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    if (result.bytes.empty()) return;
    lastGood = Clock::now();
    trouble = false;
    frames.put(live, std::move(result));
}
@end
