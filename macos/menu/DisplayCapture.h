#pragma once
#import <AppKit/AppKit.h>
#include "follow.hpp"
#include "../image.hpp"

// Created only while the one paired peer is online. This object has no
// reference to the RTC engine, its audio pump, or the input device.
@interface BridgeDisplayCapture : NSObject
- (instancetype)initWithVideo:(VideoConfig)video pinnedMain:(CGDirectDisplayID)pinned;
- (void)allowOtherDisplays:(const DisplaySet &)extras;
- (void)poll;
- (CGDirectDisplayID)selected;
- (BOOL)retrying;
- (Jpeg)takeFrame;
- (void)stop;
@end

inline CGDirectDisplayID screenID(NSScreen *screen) {
    return [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
}
