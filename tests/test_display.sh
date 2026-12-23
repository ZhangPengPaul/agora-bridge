#!/bin/sh
# Offline. Requires the header files prepared by macos/build.py.
set -eu
umask 077
cd "$(dirname "$0")/.."
mkdir -p build
testdir=tests
for unit in follow_test screen_switch; do
    xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror "$testdir/$unit.cpp" \
        -framework CoreFoundation -framework CoreGraphics -framework ImageIO -o "build/$unit"
    "build/$unit"
done
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -Wno-unused-parameter \
    -fobjc-arc -mmacosx-version-min=14.2 -Fbuild/rtc/agora/AgoraRtcKit.xcframework/macos-arm64_x86_64 \
    "$testdir/menu_switch_test.mm" macos/menu/DisplayCapture.mm \
    -framework AppKit -framework CoreGraphics -framework CoreFoundation \
    -framework ScreenCaptureKit -framework CoreMedia -framework CoreVideo -framework ImageIO -framework Security \
    -o build/menu-switch
build/menu-switch
