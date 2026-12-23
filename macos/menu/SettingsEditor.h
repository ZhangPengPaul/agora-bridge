#pragma once
#include "config.hpp"
#import <AppKit/AppKit.h>

// A modal editor shown only after the old RTC session has been destroyed.
// Never put the original CoreS3 credentials into editable fields.
@interface BridgeSettingsEditor : NSObject {
    BridgeSettings draft;
    NSPopUpButton *device;
    NSSegmentedControl *mode, *auth;
    NSTextField *token;
    NSTextField *project, *channel, *remote, *local, *width, *height, *fps, *hint, *limits, *problem;
    NSButton *reset;
}
- (BOOL)edit:(BridgeSettings &)current store:(const BridgeStore &)store;
@end

@implementation BridgeSettingsEditor
- (void)modeChanged:(id)sender {
    BOOL video = mode.selectedSegment == 1;
    width.enabled = height.enabled = fps.enabled = reset.enabled = video;
    limits.stringValue = !video ? @"只接收设备语音，不申请录屏权限。" :
        device.indexOfSelectedItem == 0 ? @"等比缩放，最大 320 × 208。建议 3 fps。" :
        draft.isMosaico() ? @"ESP-Mosaico 最大 480 × 416。建议 3 fps。" :
        draft.isAD35() ? @"AD35-S3 最大 480 × 288。建议 3 fps。" :
        @"等比缩放，最长边 1280，最多 921,600 像素。";
    problem.stringValue = @"";
}
- (void)showVideo:(VideoConfig)video {
    width.intValue = video.width;
    height.intValue = video.height;
    fps.intValue = video.fps;
}
- (void)defaults:(id)sender {
    [self showVideo:device.indexOfSelectedItem == 0 ? VideoConfig{} :
        draft.isMosaico() ? VideoConfig{480, 416, 3} :
        (draft.isAD35() ? VideoConfig{480, 288, 3} : VideoConfig{640, 360, 5})];
    problem.stringValue = @"";
}
- (void)authChanged:(id)sender {
    token.enabled = auth.enabled && auth.selectedSegment == 0;
    hint.stringValue = !auth.enabled ? @"旧配对只读，导入文件可添加新版配对。" :
        token.enabled ? @"仅填 Mac 的 RTC Token，勿填项目证书。" : @"仅限隔离测试，未启用 Token 鉴权。";
}
- (void)deviceChanged:(id)sender {
    draft.device = static_cast<DeviceSlot>(device.indexOfSelectedItem);
    const auto &p = draft.selectedPair();
    const BOOL legacy = draft.isCore() && !p;
    for (NSTextField *field in @[project, channel, remote, local, token]) {
        field.enabled = !legacy;
        field.stringValue = @"";
        field.placeholderString = legacy ? @"沿用原配对" : @"";
    }
    auth.enabled = !legacy;
    auth.selectedSegment = legacy || (p && !p->rtcToken()) ? 1 : 0;
    if (!legacy) {
        project.placeholderString = @"32 位十六进制";
        channel.placeholderString = @"与设备一致的频道名称";
        remote.placeholderString = local.placeholderString = @"正整数";
        token.placeholderString = @"Mac Token · 存入本机钥匙串";
        if (p) {
            project.stringValue = [NSString stringWithUTF8String:p->app.c_str()];
            channel.stringValue = [NSString stringWithUTF8String:p->room.c_str()];
            remote.stringValue = [NSString stringWithFormat:@"%u", p->board];
            local.stringValue = [NSString stringWithFormat:@"%u", p->mac];
            token.stringValue = [NSString stringWithUTF8String:p->token.c_str()];
        }
    }
    [self authChanged:nil];
    mode.selectedSegment = draft.active().shareScreen ? 1 : 0;
    [self showVideo:draft.active().video];
    [self modeChanged:nil];
}
- (void)importProfile:(id)sender {
    NSOpenPanel *picker = [NSOpenPanel openPanel];
    picker.message = @"选择 tools/setup.py 生成的 mac.agorapair 文件。";
    picker.canChooseDirectories = NO;
    picker.allowsMultipleSelection = NO;
    if ([picker runModal] != NSModalResponseOK || !picker.URL) return;
    try {
        draft.importPair(picker.URL.fileSystemRepresentation);
        [device selectItemAtIndex:static_cast<NSInteger>(draft.device)];
        [self deviceChanged:nil];
    } catch (const std::exception &) {
        problem.stringValue = @"无法导入：请选择本机生成的 .agorapair（0600）。支持 CoreS3、AD35-S3、ESP-Mosaico。";
    }
}
- (BOOL)save:(const BridgeStore &)store {
    auto candidate = draft;
    auto &media = candidate.active();
    media.shareScreen = mode.selectedSegment == 1;
    if (auth.enabled) {
        try {
            auto &slot = candidate.selectedPair();
            const auto preset = candidate.preset();
            const auto secret = auth.selectedSegment != 1
                ? Pair::credential("token",token.stringValue.UTF8String) : std::string{};
            slot.emplace(project.stringValue.UTF8String, channel.stringValue.UTF8String,
                         positiveNumber(remote.stringValue.UTF8String),
                         positiveNumber(local.stringValue.UTF8String), secret);
            slot->preset = preset;
        } catch (const std::exception &) {
            problem.stringValue = @"请检查 App ID、频道、两端不同的 UID 和所选模式的 Mac RTC Token。";
            return NO;
        }
    }
    if (media.shareScreen) {
        try {
            media.video = {videoNumber(width.stringValue.UTF8String), videoNumber(height.stringValue.UTF8String),
                           videoNumber(fps.stringValue.UTF8String)};
            candidate.validate();
        } catch (const std::exception &) {
            problem.stringValue = @"宽高须为不小于 64 的偶数且不超过设备上限。帧率为 1–15 的整数。";
            return NO;
        }
    }
    try {
        store.save(candidate);
        draft = candidate;
        return YES;
    } catch (const std::exception &) {
        problem.stringValue = @"请先导入配对文件，或检查钥匙串及设置目录权限。";
        return NO;
    }
}
- (NSView *)makeForm:(const BridgeSettings &)current {
    draft = current;
    NSView *form = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 420, 462)];
    auto put = ^(NSView *view, CGFloat x, CGFloat y, CGFloat w, CGFloat h) {
        view.frame = NSMakeRect(x, y, w, h);
        [form addSubview:view];
    };
    auto caption = ^(NSString *text, CGFloat x, CGFloat y) {
        NSTextField *label = [NSTextField labelWithString:text];
        put(label, x, y + 3, label.fittingSize.width + 3, 20);
    };
    auto field = ^(NSString *name, CGFloat x, CGFloat y, CGFloat w, BOOL secret) {
        NSTextField *item = secret ? [[NSSecureTextField alloc] init] : [NSTextField textFieldWithString:@""];
        item.accessibilityLabel = name;
        item.usesSingleLineMode = YES;
        put(item, x, y, w, 26);
        return item;
    };
    caption(@"配对设备", 2, 429);
    device = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    [device addItemsWithTitles:@[@"CoreS3", @"AD35-S3 / 自定义", @"ESP-Mosaico"]];
    [device selectItemAtIndex:static_cast<NSInteger>(draft.device)];
    device.target = self;
    device.action = @selector(deviceChanged:);
    put(device, 88, 429, 194, 28);
    put([NSButton buttonWithTitle:@"导入配对文件…" target:self action:@selector(importProfile:)],
        285, 429, 133, 28);
    hint = [NSTextField labelWithString:@""];
    put(hint, 92, 402, 326, 20);
    caption(@"App ID", 2, 366);
    project = field(@"App ID", 92, 366, 322, YES);
    caption(@"RTC 频道", 2, 332);
    channel = field(@"RTC 频道", 92, 332, 322, YES);
    caption(@"设备 UID", 2, 298);
    remote = field(@"设备 UID", 92, 298, 114, NO);
    caption(@"Mac UID", 228, 298);
    local = field(@"Mac UID", 300, 298, 114, NO);
    caption(@"鉴权方式", 2, 257);
    auth = [NSSegmentedControl segmentedControlWithLabels:@[@"Token（推荐）", @"仅 App ID（调试）"]
        trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(authChanged:)];
    auth.segmentDistribution = NSSegmentDistributionFillEqually;
    put(auth, 90, 257, 326, 29);
    caption(@"Mac Token", 2, 218);
    token = field(@"Mac Token", 92, 218, 322, YES);
    NSBox *divider = [[NSBox alloc] init];
    divider.boxType = NSBoxSeparator;
    put(divider, 2, 199, 412, 1);
    caption(@"桥接模式", 2, 158);
    mode = [NSSegmentedControl segmentedControlWithLabels:@[@"纯语音", @"语音 + 屏幕回传"]
        trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(modeChanged:)];
    mode.segmentDistribution = NSSegmentDistributionFillEqually;
    put(mode, 90, 158, 326, 29);
    caption(@"分辨率上限", 2, 117);
    width = field(@"宽度", 92, 117, 64, NO);
    caption(@"×", 164, 117);
    height = field(@"高度", 182, 117, 64, NO);
    caption(@"px", 254, 117);
    reset = [NSButton buttonWithTitle:@"恢复画面预设" target:self action:@selector(defaults:)];
    put(reset, 366, 116, 130, 28);
    caption(@"目标帧率", 2, 81);
    fps = field(@"目标帧率", 92, 81, 64, NO);
    caption(@"fps（1–15）", 164, 81);
    limits = [NSTextField labelWithString:@""];
    put(limits, 92, 54, 326, 20);
    hint.textColor = limits.textColor = NSColor.secondaryLabelColor;
    hint.font = limits.font = [NSFont systemFontOfSize:12];
    problem = [NSTextField wrappingLabelWithString:@""];
    problem.textColor = NSColor.systemRedColor;
    put(problem, 2, 2, 412, 42);
    [self deviceChanged:nil];
    return form;
}
- (BOOL)edit:(BridgeSettings &)current store:(const BridgeStore &)store {
    NSAlert *panel = [[NSAlert alloc] init];
    panel.messageText = @"设备与桥接设置";
    panel.informativeText = @"桥接已暂停。导入后请检查配对和屏幕回传设置，保存后手动启动桥接。";
    [panel addButtonWithTitle:@"保存"];
    [panel addButtonWithTitle:@"取消"];
    panel.accessoryView = [self makeForm:current];
    [NSApp activateIgnoringOtherApps:YES];
    while ([panel runModal] == NSAlertFirstButtonReturn) {
        if ([self save:store]) {
            current = draft;
            return YES;
        }
    }
    return NO;
}
@end
