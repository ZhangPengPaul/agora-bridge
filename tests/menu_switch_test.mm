// Exercise the real menu actions and audio pump, without creating a status
// item, joining a room, reading preferences, capturing a display or using HAL.
#include "../macos/session.hpp"
#include "../macos/menu/inputs.hpp"
#import "../macos/menu/SettingsEditor.h"
#import "../macos/menu/DisplayCapture.h"
#include <cassert>

static unsigned joins, ends, pulls, writes, publications;
static bool failVideo;
struct TestInputs {
    std::string device = "original", saved;
    std::string current() const { return device; }
    std::string previous() const { return saved; }
    void remember(const std::string &p) { saved=p; }
    bool choose(const std::string &d) { ++writes; device=d; return true; }
    bool inUse() const { return false; }
    static ReaderState loopbackReaders() { return ReaderState::idle; }
};
struct TestOutput {
    explicit TestOutput(AudioPipe &) {}
    void start() {}
    bool valid() const { return true; }
    std::atomic<unsigned long> rendered{0};
};
struct TestCall {
    bool connected=false, online=false, failed=false, seen=false, unpaired=false, captureStopped=false, tokenSoon=false;
    std::atomic<int> rtcError{0};
    unsigned wrongFormat=0;
    PreviewSize last{};
    TestCall(Pair &, AudioPipe &, ScreenTarget t, VideoInput feed, VideoConfig) {
        assert(!t.enabled() && feed==VideoInput::desktop);
    }
    ~TestCall() { ++ends; }
    void start() { ++joins; connected=online=seen=true; }
    int drain() { ++pulls; return 0; }
    bool wantsDesktopFrame() const { return online; }
    void tickScreen(Jpeg j) {
        if (failVideo) throw std::runtime_error("test");
        ++publications;
        last=j.size;
    }
    unsigned jpegCount() const { return publications; }
    PreviewSize frameSize() const { return last; }
};

#define CoreInputs TestInputs
#define VirtualOutput TestOutput
#define Session TestCall
#define CGMainDisplayID() 1U
#define CGPreflightScreenCaptureAccess() true
#define CGRequestScreenCaptureAccess() (std::abort(),false)
#define sessionUnlocked() true
#define main unusedApplicationMain
#include "../macos/menu/App.mm"
#undef main

@interface MenuHarness : BridgeApp
- (void)exercise;
@end
@implementation MenuHarness
- (void)exercise {
    runtime = std::make_unique<Runtime>();
    configured=YES;
    runtime->start(Pair(std::string(32,'a'),"test",15,16), config.active());
    rtcItem = [NSMenuItem new];
    detail = [NSTextField labelWithString:@""];
    [self refresh];
    assert([rtcItem.title hasPrefix:@"Agora RTC"] && [rtcItem.title containsString:@"连接中"]);
    assert([detail.stringValue isEqualToString:@"正在连接 Agora RTC"]);
    runtime->tick();
    assert(runtime->online() && runtime->routed() && writes==1);
    [self refresh];
    assert([rtcItem.title hasPrefix:@"Agora RTC"] && [rtcItem.title containsString:@"已连接"]);
    layoutMain=1;
    available=approved={2};
    NSMenu *list=[[NSMenu alloc] initWithTitle:@"test"];
    list.autoenablesItems=NO;
    [self sourceMenu:list];
    assert(!following && [list itemAtIndex:0].state==NSControlStateValueOn && [list itemAtIndex:1].enabled);
    // No poll: no real capture. Driving NSMenu does not pause the call.
    for(int i=0;i<20;++i) {
        [list performActionForItemAtIndex:(i+1)%2];
        assert(following==!(i%2));
        runtime->tick();
        runtime->submit(Jpeg{{i%2?444:480, i%2?288:270},{0xff,0xd8,0xff,0xd9}});
        assert(runtime->phase()==MenuPhase::sharing && runtime->routed());
    }
    assert(joins==1 && ends==0 && writes==1 && pulls==20 && publications==20);
    [list performActionForItemAtIndex:1];
    NSMenuItem *extra=[NSMenuItem new]; extra.tag=2;
    [self toggleDisplay:extra];
    assert(!following && approved.empty());
    [self sourceMenu:list];
    assert(![list itemAtIndex:1].enabled);
    failVideo=true;
    runtime->submit(Jpeg{{320,180},{1}});
    runtime->tick();
    assert(!runtime->videoReady() && runtime->videoIssue==Issue::screen);
    assert(runtime->online() && runtime->routed() && pulls==21 && writes==1 && ends==0);
    runtime->pause();
    assert(ends==1 && writes==2);
    config.core.shareScreen=false;
    sourceItem=[NSMenuItem new];
    [self refresh];
    assert(sourceItem.hidden);
    assert([rtcItem.title hasPrefix:@"Agora RTC"] && [rtcItem.title containsString:@"已断开"]);
}
@end

int main(){
    @autoreleasepool{
        [NSApplication sharedApplication];
        [[MenuHarness new] exercise];
        puts("PASS 20 live NSMenu actions, one mock RTC join, uninterrupted drain, no reroute; video error isolated");
    }
}
