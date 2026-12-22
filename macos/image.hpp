#pragma once
#include "screen.hpp"
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <vector>

// Owned JPEG, shared by the SDK screen observer and the ScreenCaptureKit source.
struct Jpeg {
    PreviewSize size{};
    std::vector<uint8_t> bytes;
};

inline Jpeg encodeRGBA(const uint8_t *src, int width, int height, int stride,
                       PreviewSize source = {}, VideoConfig box = {}, bool bgra = false) {
    const auto size = previewSize(width, height, source, box);
    if (!src || !fitsPanel(size.width, size.height, box) || stride < width * 4 || stride > width * 4 + 4096)
        return {};
    auto space = CGColorSpaceCreateDeviceRGB();
    auto provider = CGDataProviderCreateWithData(nullptr, src, size_t(stride) * height, nullptr);
    if (!provider || !space) {
        if (provider)
            CGDataProviderRelease(provider);
        if (space)
            CGColorSpaceRelease(space);
        return {};
    }
    constexpr auto format = uint32_t(kCGImageAlphaNoneSkipLast) | uint32_t(kCGBitmapByteOrder32Big);
    const auto inputFormat = bgra
        ? uint32_t(kCGImageAlphaNoneSkipFirst) | uint32_t(kCGBitmapByteOrder32Little) : format;
    auto raw = CGImageCreate(width, height, 8, 32, stride, space, inputFormat, provider, nullptr, true,
                             kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    auto canvas = CGBitmapContextCreate(nullptr, size.width, size.height, 8, 0, space, format);
    CGColorSpaceRelease(space);
    if (!canvas || !raw) {
        CGImageRelease(raw);
        CGContextRelease(canvas);
        return {};
    }
    CGContextSetInterpolationQuality(canvas, kCGInterpolationHigh);
    CGContextDrawImage(canvas, CGRectMake(0, 0, size.width, size.height), raw);
    CGImageRelease(raw);
    auto resized = CGBitmapContextCreateImage(canvas);
    CGContextRelease(canvas);
    if (!resized)
        return {};
    auto data = CFDataCreateMutable(nullptr, 0);
    if (!data) {
        CGImageRelease(resized);
        return {};
    }
    Jpeg frame;
    // Detailed desktops may exceed the profile's frame limit.
    // Retry at lower quality without changing the negotiated image dimensions.
    for (double quality : {0.72, 0.42, 0.20, 0.08, 0.01}) {
        CFDataSetLength(data, 0);
        auto dest = CGImageDestinationCreateWithData(data, CFSTR("public.jpeg"), 1, nullptr);
        if (!dest) break;
        auto value = CFNumberCreate(nullptr, kCFNumberDoubleType, &quality);
        const void *keys[] = {kCGImageDestinationLossyCompressionQuality};
        const void *values[] = {value};
        auto settings = CFDictionaryCreate(nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
        CGImageDestinationAddImage(dest, resized, settings);
        CFRelease(settings);
        CFRelease(value);
        if (CGImageDestinationFinalize(dest)) {
            auto bytes = CFDataGetBytePtr(data);
            auto len = jpegLength(bytes, CFDataGetLength(data), box.jpegBudget());
            if (len && len <= box.jpegBudget()) {
                frame.size = size;
                frame.bytes.assign(bytes, bytes + len);
            }
        }
        CFRelease(dest);
        if (!frame.bytes.empty()) break;
    }
    CFRelease(data);
    CGImageRelease(resized);
    return frame;
}
