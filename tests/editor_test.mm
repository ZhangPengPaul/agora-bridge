// Construct the native form without presenting a window or launching Bridge.
#import "../macos/menu/SettingsEditor.h"
#include <cassert>
#include <cstdio>

@interface TestEditor : BridgeSettingsEditor
- (void)exercise:(const BridgeStore &)store;
@end
@implementation TestEditor
- (void)exercise:(const BridgeStore &)store {
    NSView *form = [self makeForm:store.load()];
    assert(form && !project.enabled && !channel.enabled && width.enabled);
    assert(!project.stringValue.length && !channel.stringValue.length);
    assert(width.intValue == 320 && height.intValue == 208 && fps.intValue == 3);
    width.intValue = 640;
    assert(![self save:store]);
    [self defaults:nil];
    mode.selectedSegment = 0;
    [self modeChanged:nil];
    assert(!fps.enabled && !width.enabled && !height.enabled);
    assert([self save:store] && !store.load().active().shareScreen);

    [device selectItemAtIndex:1];
    [self deviceChanged:nil];
    assert(project.enabled && !fps.enabled);
    assert(![self save:store]);
    project.stringValue = @"0123456789abcdef0123456789abcdef";
    channel.stringValue = @"test-peer";
    remote.stringValue = @"23";
    local.stringValue = @"24";
    assert(auth.selectedSegment==0 && token.enabled && ![self save:store]);
    auth.selectedSegment=1;
    [self authChanged:nil];
    assert(!token.enabled);
    assert([self save:store]);
    assert(store.resolve(store.load()).board == 23);
    mode.selectedSegment = 1;
    [self modeChanged:nil];
    assert(width.enabled && height.enabled && fps.enabled && reset.enabled);
    width.intValue = 800;
    height.intValue = 480;
    fps.intValue = 9;
    assert([self save:store]);
    auto result = store.load();
    assert(!result.isCore() && result.active().shareScreen && result.active().video.fps == 9);
    [device selectItemAtIndex:0];
    [self deviceChanged:nil];
    assert(!width.enabled && width.intValue == 320 && !project.stringValue.length);
    assert([self save:store] && store.load().isCore());
    assert(store.load().custom.video.width == 800);
    [device selectItemAtIndex:2];
    [self deviceChanged:nil];
    assert(project.enabled && width.intValue==480 && height.intValue==416);
    project.stringValue = @"0123456789abcdef0123456789abcdef";
    channel.stringValue = @"mosaico-test";
    remote.stringValue = @"32";
    local.stringValue = @"33";
    auth.selectedSegment = 1;
    [self authChanged:nil];
    mode.selectedSegment = 1;
    [self modeChanged:nil];
    height.intValue = 480;
    assert(![self save:store]);
    [self defaults:nil];
    assert([self save:store]);
    auto mosaic = store.load();
    assert(store.resolve(mosaic).preset == "esp-mosaico" && mosaic.active().video.height==416);
    assert(mosaic.customPair->board==23 && mosaic.custom.video.width==800);
    [device selectItemAtIndex:1];
    [self deviceChanged:nil];
    assert([remote.stringValue isEqualToString:@"23"] && width.intValue==800);
}
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2);
        [NSApplication sharedApplication];
        auto root = std::filesystem::path(argv[1]) / "editor-fixture";
        if (!std::filesystem::create_directory(root)) return 2;
        auto original = root / "CoreS3 Bridge" / "room";
        std::filesystem::create_directory(original.parent_path());
        std::ofstream(original) << std::string(32, 'a') << "\nmic_" << std::string(32,'f') << "\n100000\n1000001\n";
        chmod(original.c_str(), 0600);
        [[[TestEditor alloc] init] exercise:BridgeStore(root)];
        puts("PASS offscreen AppKit form: legacy preset, mode, validation, pairing, limits, restore");
    }
}
