#include "runtime.hpp"
#import "SettingsEditor.h"
#import "DisplayCapture.h"
#import "Keychain.h"

static BridgeStore bridgeStore() {
    NSURL *support = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                        inDomains:NSUserDomainMask].firstObject;
    static KeychainVault vault;
    return BridgeStore(support.fileSystemRepresentation, &vault);
}
static void stopSignal(int) { interrupted = 1; }
static NSString *issueText(Issue issue) {
    switch (issue) {
        case Issue::none: return @"已暂停";
        case Issue::permission: return @"请允许录屏，然后重新连接";
        case Issue::display: return @"屏幕已锁定或主屏已变化";
        case Issue::pair: return @"请检查设备与桥接设置";
        case Issue::input: return @"无法切换默认输入";
        case Issue::audioBusy: return @"请先结束其他录音，再连接";
        case Issue::driver: return @"检查 BlackHole 2ch · 48 kHz";
        case Issue::changed: return @"输入已手动切换，已暂停";
        case Issue::stranger: return @"发现非配对设备，已停止";
        case Issue::auth: return @"鉴权失败，请更新配对或 Token";
        case Issue::rtc: return @"音频接收异常，请重新连接";
        case Issue::screen: return @"屏幕回传已停止，请重新连接";
        case Issue::interrupted: return @"系统休眠，已暂停";
        case Issue::network: return @"网络中断";
        case Issue::boardLeft: return @"设备已离线";
    }
}
static NSImage *symbol(NSString *name) {
    return [NSImage imageWithSystemSymbolName:name accessibilityDescription:nil];
}

struct ReaderLabel {
    NSString *dot, *text, *tip;
};
static ReaderLabel readerLabel(ReaderState readers) {
    switch (readers) {
        case ReaderState::idle:
            return {@"🟠", @"等待语音应用接入", @"还没有应用读取 BlackHole。使用 Skydive 时，请选择 Session → Start Voice。"};
        case ReaderState::active:
            return {@"🟢", @"虚拟麦克风使用中", @"有应用正在读取 BlackHole，不代表 Skydive 已识别语音。"};
        case ReaderState::unknown:
            return {@"⚪️", @"接入状态未知", @"暂时无法确认是否有应用读取 BlackHole，正在重试。"};
    }
}

@interface BridgeApp : NSObject <NSApplicationDelegate, NSMenuDelegate> {
    std::unique_ptr<Runtime> runtime;
    BridgeSettings config;
    BOOL configured;
    NSStatusItem *tray;
    NSMenu *menu;
    NSMenuItem *sourceItem;
    BridgeDisplayCapture *capture;
    DisplaySet available, approved;
    CGDirectDisplayID layoutMain, displayed;
    BOOL following;
    NSImageView *badge;
    NSTextField *headline, *detail;
    NSMenuItem *deviceItem, *rtcItem, *audioItem, *readerItem, *screenItem, *toggle, *retry, *configure, *permission, *quit;
    ReaderState readers;
    BOOL checkingReaders;
    NSTimer *timer;
    id<NSObject> mediaActivity;
    Clock::time_point refreshAt;
    BOOL waitingToQuit, dialogActive, ticking;
}
@end

@implementation BridgeApp
- (NSMenuItem *)add:(NSString *)title icon:(NSString *)name action:(SEL)action {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:@""];
    item.target = self;
    item.image = symbol(name);
    item.enabled = action != nil;
    [menu addItem:item];
    return item;
}
- (void)buildMenu {
    tray = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    tray.button.imagePosition = NSImageLeading;
    tray.button.title = @" Agora Bridge";
    menu = [[NSMenu alloc] initWithTitle:@"Agora Bridge"];
    menu.delegate = self;
    menu.autoenablesItems = NO;
    menu.minimumWidth = 288;
    NSMenuItem *header = [[NSMenuItem alloc] init];
    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 288, 65)];
    badge = [[NSImageView alloc] initWithFrame:NSMakeRect(17, 15, 34, 34)];
    badge.imageScaling = NSImageScaleProportionallyUpOrDown;
    [view addSubview:badge];
    headline = [NSTextField labelWithString:@""];
    headline.frame = NSMakeRect(61, 33, 222, 21);
    headline.font = [NSFont systemFontOfSize:14 weight:NSFontWeightSemibold];
    [view addSubview:headline];
    detail = [NSTextField labelWithString:@""];
    detail.frame = NSMakeRect(61, 11, 222, 19);
    detail.font = [NSFont systemFontOfSize:12];
    detail.textColor = NSColor.secondaryLabelColor;
    detail.lineBreakMode = NSLineBreakByTruncatingTail;
    [view addSubview:detail];
    header.view = view;
    [menu addItem:header];
    [menu addItem:NSMenuItem.separatorItem];
    deviceItem = [self add:@"" icon:@"externaldrive.connected.to.line.below" action:nil];
    rtcItem = [self add:@"" icon:@"antenna.radiowaves.left.and.right" action:nil];
    audioItem = [self add:@"" icon:@"mic" action:nil];
    readerItem = [menu addItemWithTitle:@"" action:nil keyEquivalent:@""];
    readerItem.enabled = NO;
    screenItem = [self add:@"" icon:@"display" action:nil];
    sourceItem = [self add:@"画面来源" icon:@"rectangle.on.rectangle" action:nil];
    sourceItem.submenu = [[NSMenu alloc] initWithTitle:@"画面来源"];
    sourceItem.submenu.autoenablesItems = NO;
    sourceItem.submenu.delegate = self;
    [menu addItem:NSMenuItem.separatorItem];
    toggle = [self add:@"暂停桥接" icon:@"pause.circle" action:@selector(toggle:)];
    retry = [self add:@"重新连接" icon:@"arrow.clockwise" action:@selector(retry:)];
    configure = [self add:@"设备与桥接设置…" icon:@"slider.horizontal.3" action:@selector(configure:)];
    configure.keyEquivalent = @",";
    permission = [self add:@"打开录屏权限设置…" icon:@"lock.shield" action:@selector(settings:)];
    [menu addItem:NSMenuItem.separatorItem];
    quit = [self add:@"退出 Agora Bridge" icon:@"power" action:@selector(quit:)];
    quit.keyEquivalent = @"q";
    tray.menu = menu;
}

// These controls never call connect, pause, input routing or the device editor.
// Approval is local to this app run and device; joining a new display is opt-in.
- (void)stopVideo {
    [capture stop];
    capture = nil;
    displayed = 0;
    runtime->resetVideoMeter();
}
- (void)applySource {
    if (approved.empty()) following = NO;
    if (capture) {
        const DisplaySet extras = following ? approved : DisplaySet{};
        [capture allowOtherDisplays:extras];
        if (capture.selected != displayed) runtime->resetVideoMeter();
    }
    [self refresh];
}
- (void)screensChanged:(NSNotification *)note {
    if (!runtime || !configured || !config.active().shareScreen) return;
    const auto main = CGMainDisplayID();
    DisplaySet attached;
    for (NSScreen *screen in NSScreen.screens) {
        auto did = screenID(screen);
        if (did && did != main && !CGDisplayMirrorsDisplay(did)) attached.insert(did);
    }
    if (!layoutMain || layoutMain != main) {
        following = NO;
        approved = attached; // initial checklist, only effective after explicit selection
    } else {
        for (auto did : available) if (!attached.count(did)) approved.erase(did);
    }
    available = std::move(attached);
    layoutMain = main;
    if (runtime->pinnedMain() && runtime->pinnedMain() != main) runtime->videoIssue = Issue::display;
    // Geometry or scaling may have changed even if the ID stayed the same.
    [self stopVideo];
    [self applySource];
}
- (void)chooseSource:(NSMenuItem *)item {
    following = item.tag == 1;
    [self applySource];
}
- (void)toggleDisplay:(NSMenuItem *)item {
    const auto did = CGDirectDisplayID(item.tag);
    if (!available.count(did)) return;
    if (!approved.erase(did)) approved.insert(did);
    [self applySource];
}
- (void)sourceMenu:(NSMenu *)list {
    [list removeAllItems];
    NSMenuItem *(^choice)(NSString *, SEL, NSInteger, BOOL) =
        ^NSMenuItem *(NSString *label, SEL action, NSInteger tag, BOOL checked) {
            NSMenuItem *item = [list addItemWithTitle:label action:action keyEquivalent:@""];
            item.target = self;
            item.tag = tag;
            item.state = checked ? NSControlStateValueOn : NSControlStateValueOff;
            item.enabled = action != nil;
            return item;
        };
    choice(@"固定主屏", @selector(chooseSource:), 0, !following);
    NSString *title = approved.empty() ? @"智能跟屏 · 请先勾选其他屏幕" :
        [NSString stringWithFormat:@"智能跟屏 · 仅下方勾选的 %zu 块屏幕", approved.size()+1];
    choice(title, @selector(chooseSource:), 1, following).enabled = !approved.empty();
    [list addItem:NSMenuItem.separatorItem];
    choice(@"允许回传整屏 · 仅本次运行", nil, 0, NO);
    for (NSScreen *screen in NSScreen.screens) {
        auto did = screenID(screen);
        if (did != layoutMain && !available.count(did)) continue;
        const BOOL main = did == layoutMain;
        NSString *name = [NSString stringWithFormat:@"%lu · %@%@", (unsigned long)
            ([NSScreen.screens indexOfObject:screen] + 1), screen.localizedName, main ? @"（主屏）" : @""];
        choice(name, main ? nil : @selector(toggleDisplay:), did, main || approved.count(did));
    }
}
- (void)tickVideo {
    if (!runtime->videoReady()) {
        if (capture) [self stopVideo];
        return;
    }
    if (!capture) {
        capture = [[BridgeDisplayCapture alloc] initWithVideo:config.active().video pinnedMain:runtime->pinnedMain()];
        if (following) [capture allowOtherDisplays:approved];
    }
    [capture poll];
    if (displayed != capture.selected) {
        displayed = capture.selected;
        runtime->resetVideoMeter();
        refreshAt = {};
    }
    if (runtime->wantsVideo()) runtime->submit([capture takeFrame]);
}

- (void)refresh {
    Runtime &r = *runtime;
    if (capture && !r.videoReady()) [self stopVideo];
    if (r.online() && !mediaActivity) {
        mediaActivity = [NSProcessInfo.processInfo
            beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical
            reason:@"Agora Bridge RTC session"];
    } else if (!r.online() && mediaActivity) {
        [NSProcessInfo.processInfo endActivity:mediaActivity];
        mediaActivity = nil;
    }
    const BOOL active = r.enabled;
    const BOOL routed = r.routed();
    if (!routed) readers = ReaderState::unknown;
    const BOOL sharing = r.phase() == MenuPhase::sharing;
    const BOOL pending = r.restoration != RouteResult::ok;
    const auto &profile = config.active();
    NSString *device = config.isCore() ? @"CoreS3" : config.isMosaico() ? @"ESP-Mosaico" : (config.isAD35() ? @"AD35-S3" : @"自定义设备");
    NSString *title = @"Agora Bridge", *sub = issueText(r.issue), *icon = @"pause.circle";
    NSColor *color = NSColor.secondaryLabelColor;
    if (pending) {
        title = waitingToQuit ? @"等待恢复麦克风并退出" : @"等待恢复麦克风";
        sub = r.restoration == RouteResult::recording ? @"请先结束 Skydive 或其他录音" : @"请重新连接原输入设备";
        color = NSColor.systemOrangeColor;
        icon = @"mic.slash";
    } else if (active) {
        switch (r.phase()) {
            case MenuPhase::connecting:
                title = [device stringByAppendingString:@" · 连接中"];
                sub = r.retrySeconds() ? [NSString stringWithFormat:@"%@ · %d 秒后重试",
                                          issueText(r.issue), r.retrySeconds()] : @"正在连接 Agora RTC";
                icon = @"arrow.triangle.2.circlepath";
                color = NSColor.systemOrangeColor;
                break;
            case MenuPhase::waiting:
                title = [device stringByAppendingString:@" · 离线"];
                sub = @"等待配对设备上线";
                icon = @"link";
                break;
            case MenuPhase::online:
                title = [device stringByAppendingString:@" · 在线"];
                sub = profile.shareScreen ? @"已连接 · 等待屏幕画面" :
                    (r.receivingVoice() ? @"纯语音 · 正在接收语音" : @"纯语音 · 不共享屏幕");
                icon = r.receivingVoice() ? @"waveform" : @"checkmark.circle";
                color = NSColor.systemGreenColor;
                break;
            case MenuPhase::sharing:
                title = [device stringByAppendingString:@" · 在线"];
                sub = r.receivingVoice() ? @"正在接收语音 · 屏幕共享中" :
                    readers == ReaderState::active && config.isCore() ? @"屏幕共享中 · 使用设备麦克风按钮" : @"屏幕共享中";
                icon = r.receivingVoice() ? @"waveform" : @"rectangle.inset.filled.and.person.filled";
                color = NSColor.systemGreenColor;
                break;
        }
    } else if (r.issue != Issue::none && r.issue != Issue::interrupted) {
        icon = @"exclamationmark.triangle";
        color = NSColor.systemOrangeColor;
        if (r.errorCode)
            sub = [NSString stringWithFormat:@"%@ (%d)", sub, r.errorCode];
    }
    if (r.online() && (r.videoIssue != Issue::none || capture.retrying)) {
        sub = capture.retrying ? @"语音在线 · 正在重试画面" : @"语音在线 · 画面已停止";
        color = NSColor.systemOrangeColor;
    }
    headline.stringValue = title;
    detail.stringValue = sub;
    detail.toolTip = sub;
    badge.image = symbol(icon) ?: symbol(@"display");
    badge.contentTintColor = color;
    tray.button.image = sharing ? symbol(@"record.circle.fill") : badge.image;
    const auto label = readerLabel(readers);
    readerItem.hidden = !routed;
    readerItem.title = [NSString stringWithFormat:@"%@  %@", label.dot, label.text];
    readerItem.toolTip = label.tip;
    tray.button.title = routed ? [@" Agora Bridge " stringByAppendingString:label.dot] : @" Agora Bridge";
    NSString *summary = [NSString stringWithFormat:@"%@ · %@", title, sub];
    if (routed) summary = [summary stringByAppendingFormat:@" · %@", label.text];
    tray.button.toolTip = routed ? [summary stringByAppendingFormat:@"\n%@", label.tip] : summary;
    tray.button.accessibilityLabel = summary;
    deviceItem.title = configured ? [NSString stringWithFormat:@"设备    %@ · %@", device,
        profile.shareScreen ? @"语音 + 屏幕回传" : @"纯语音"] : @"设备    尚未配对";
    NSString *rtcStatus = r.joined() ? @"已连接" : (active ? @"连接中" : @"已断开");
    rtcItem.title = [@"Agora RTC    " stringByAppendingString:rtcStatus];
    const auto &selectedPair = config.selectedPair();
    if (configured) {
        NSString *auth = r.expiring() ? @"Token 即将过期" :
            (selectedPair && selectedPair->rtcToken() ? @"Token" : @"仅 App ID · 调试");
        rtcItem.title = [rtcItem.title stringByAppendingFormat:@" · %@", auth];
    }
    audioItem.title = (routed || pending) ? @"系统输入    BlackHole 2ch" : @"系统输入    未接管";
    auto size = r.dimensions();
    sourceItem.hidden = !configured || !profile.shareScreen;
    sourceItem.enabled = !pending && r.videoIssue == Issue::none;
    NSString *which = following ? @"智能跟屏" : @"固定主屏";
    if (sharing && displayed) {
        for (NSScreen *screen in NSScreen.screens) {
            if (screenID(screen) == displayed)
                which = [which stringByAppendingFormat:@" · %@", screen.localizedName];
        }
    }
    sourceItem.title = [@"画面来源    " stringByAppendingString:which];
    if (!configured || !profile.shareScreen) screenItem.title = @"屏幕回传    已关闭";
    else if (r.videoIssue != Issue::none) screenItem.title = [@"屏幕回传    " stringByAppendingString:issueText(r.videoIssue)];
    else screenItem.title = [NSString stringWithFormat:@"屏幕回传    %@ %d × %d · 目标 %d fps",
        sharing ? @"JPEG" : @"未发送 · 上限", sharing ? size.width : profile.video.width,
        sharing ? size.height : profile.video.height, profile.video.fps];
    toggle.title = active ? @"暂停桥接" : @"启动桥接";
    toggle.image = symbol(active ? @"pause.circle" : @"play.circle");
    toggle.enabled = retry.enabled = configured && !pending;
    configure.enabled = !pending;
    configure.title = active ? @"暂停并打开设备设置…" : @"设备与桥接设置…";
    permission.hidden = r.issue != Issue::permission && r.videoIssue != Issue::permission;
    quit.title = waitingToQuit ? @"立即退出…" : @"退出 Agora Bridge";
}
- (void)menuNeedsUpdate:(NSMenu *)sender {
    if (!runtime) return;
    if (sender == sourceItem.submenu) [self sourceMenu:sender];
    else [self refresh];
}
- (void)connect {
    [self stopVideo];
    waitingToQuit = NO;
    try {
        if (configured) runtime->start(bridgeStore().resolve(config), config.active());
        else runtime->pause(Issue::pair);
    } catch (const std::exception &) {
        runtime->pause(Issue::pair);
    }
    [self refresh];
}
- (void)configure:(id)sender {
    if (dialogActive || waitingToQuit) return;
    // Never render pairing details to the previous peer or join a new room
    // until the user explicitly starts the newly saved configuration.
    dialogActive = YES;
    [self stopVideo];
    runtime->pause();
    [self refresh];
    BridgeSettingsEditor *editor = [[BridgeSettingsEditor alloc] init];
    if ([editor edit:config store:bridgeStore()]) {
        configured = YES;
        following = NO;
        layoutMain = 0;
        [self screensChanged:nil];
    }
    if (!configured) runtime->issue = Issue::pair;
    dialogActive = NO;
    [self refresh];
}
- (void)toggle:(id)sender {
    if (runtime->enabled) {
        [self stopVideo];
        runtime->pause();
        [self refresh];
    } else [self connect];
}
- (void)retry:(id)sender { [self connect]; }
- (void)settings:(id)sender {
    [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:
        @"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture"]];
}
- (void)quit:(id)sender { [NSApp terminate:nil]; }
- (void)suspend:(NSNotification *)note {
    if (runtime && runtime->enabled) {
        [self stopVideo];
        runtime->pause(Issue::interrupted);
        [self refresh];
    }
}
// Keep HAL enumeration off the 10 ms RTC audio pump. Never queue up scans.
- (void)pollReaders {
    if (checkingReaders || readerItem.hidden) return;
    checkingReaders = YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        const auto result = CoreInputs::loopbackReaders();
        dispatch_async(dispatch_get_main_queue(), ^{
            self->checkingReaders = NO;
            if (!self->runtime || self->readers == result) return;
            self->readers = result;
            [self refresh];
        });
    });
}
- (void)tick:(NSTimer *)sender {
    if (ticking || dialogActive || !runtime) return;
    if (interrupted) { interrupted = 0; [self quit:nil]; return; }
    ticking = YES;
    runtime->tick();
    [self tickVideo];
    if (Clock::now() >= refreshAt) {
        refreshAt = Clock::now() + 500ms;
        [self refresh];
        [self pollReaders];
    }
    ticking = NO;
    if (waitingToQuit && runtime->restoration == RouteResult::ok) [self quit:nil];
}
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    runtime = std::make_unique<Runtime>();
    try {
        auto store = bridgeStore();
        config = store.load();
        (void)store.resolve(config);
        configured = YES;
    } catch (const std::exception &) {
        config.device = DeviceSlot::Custom;
        runtime->issue = Issue::pair;
    }
    // LSUIElement apps do not get a standard Edit menu for text fields.
    NSMenu *main = [[NSMenu alloc] init];
    [main addItemWithTitle:@"Agora Bridge" action:nil keyEquivalent:@""].submenu = [[NSMenu alloc] init];
    NSMenu *edit = [[NSMenu alloc] initWithTitle:@"编辑"];
    [edit addItemWithTitle:@"剪切" action:@selector(cut:) keyEquivalent:@"x"];
    [edit addItemWithTitle:@"拷贝" action:@selector(copy:) keyEquivalent:@"c"];
    [edit addItemWithTitle:@"粘贴" action:@selector(paste:) keyEquivalent:@"v"];
    [edit addItemWithTitle:@"全选" action:@selector(selectAll:) keyEquivalent:@"a"];
    [main addItemWithTitle:@"编辑" action:nil keyEquivalent:@""].submenu = edit;
    NSApp.mainMenu = main;
    [self buildMenu];
    [self screensChanged:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(screensChanged:)
        name:NSApplicationDidChangeScreenParametersNotification object:nil];
    [self refresh];
    auto center = NSWorkspace.sharedWorkspace.notificationCenter;
    for (NSString *event in @[NSWorkspaceWillSleepNotification, NSWorkspaceScreensDidSleepNotification,
                              NSWorkspaceSessionDidResignActiveNotification]) {
        [center addObserver:self selector:@selector(suspend:) name:event object:nil];
    }
    timer = [NSTimer timerWithTimeInterval:0.010 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    timer.tolerance = 0.001;
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
    if (configured && ![NSProcessInfo.processInfo.arguments containsObject:@"--paused"]) {
        [self connect];
    }
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app {
    if (!runtime) return NSTerminateNow;
    if (dialogActive) return NSTerminateCancel;
    [self stopVideo];
    runtime->pause();
    if (runtime->restoration == RouteResult::ok) return NSTerminateNow;
    const bool recording = runtime->restoration == RouteResult::recording;
    dialogActive = YES;
    NSAlert *alert = [[NSAlert alloc] init];
    alert.messageText = recording ? @"还有应用正在使用 BlackHole" : @"原麦克风暂时不可用";
    alert.informativeText = recording
        ? @"已停止桥接和共享。现在切回实体麦克风可能让正在录音的应用听到环境声音。建议先停止语音，再自动恢复并退出。"
        : @"已停止桥接和共享。请连接原输入设备以自动恢复，或保持当前输入退出。";
    [alert addButtonWithTitle:@"等待自动恢复"];
    [alert addButtonWithTitle:recording ? @"仍然恢复并退出" : @"保持当前输入退出"];
    [NSApp activateIgnoringOtherApps:YES];
    NSModalResponse response = [alert runModal];
    dialogActive = NO;
    if (response == NSAlertSecondButtonReturn && (!recording || runtime->restore(true) == RouteResult::ok))
        return NSTerminateNow;
    waitingToQuit = YES;
    [self refresh];
    return NSTerminateCancel;
}
- (void)applicationWillTerminate:(NSNotification *)note {
    [timer invalidate];
    [self stopVideo];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    if (mediaActivity) [NSProcessInfo.processInfo endActivity:mediaActivity];
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:self];
    runtime.reset();
    if (tray) [NSStatusBar.systemStatusBar removeStatusItem:tray];
}
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        umask(0077);
        if (argc == 2 && (std::string_view(argv[1]) == "--check" || std::string_view(argv[1]) == "--check-config")) {
            try {
                auto store = bridgeStore();
                auto settings = store.load();
                Pair pair = store.resolve(settings);
                const auto &profile = settings.active();
                if (std::string_view(argv[1]) == "--check-config") {
                    printf("pair=valid device=%s mode=%s box=%dx%d fps=%d auth=%s\n",
                           settings.isCore() ? "CoreS3" : settings.isMosaico() ? "esp-mosaico" : "custom", profile.shareScreen ? "screen" : "voice",
                           profile.video.width, profile.video.height, profile.video.fps,
                           pair.rtcToken() ? "token" : "app_id_only");
                    return 0;
                }
                CoreInputs inputs;
                AudioPipe pipe(pair.board);
                VirtualOutput out(pipe);
                out.start();
                std::this_thread::sleep_for(350ms);
                printf("pair=valid blackhole=%d rendered=%lu input=%s busy=%d screen_permission=%d\n",
                       int(out.valid()), out.rendered.load(),
                       inputs.current() == kLoopback ? "BlackHole" : "other",
                       int(inputs.inUse()), profile.shareScreen ? int(CGPreflightScreenCaptureAccess()) : -1);
                return out.valid() && out.rendered ? 0 : 1;
            } catch (const std::exception &e) {
                fprintf(stderr, "Cannot start: %s\n", e.what());
                return 2;
            }
        }
        signal(SIGINT, stopSignal);
        signal(SIGTERM, stopSignal);
        signal(SIGHUP, stopSignal);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        __attribute__((objc_precise_lifetime)) BridgeApp *delegate = [[BridgeApp alloc] init];
        NSApp.delegate = delegate;
        [NSApp run];
        return 0;
    }
}
