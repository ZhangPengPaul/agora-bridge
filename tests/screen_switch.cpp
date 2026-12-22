// No RTC engine, microphone, or desktop. Two same-sized screens and a live PCM pipe.
#include "../macos/menu/desktop_frame.hpp"
#include "../macos/pipe.hpp"
#include <cassert>
#include <cstdio>

static Jpeg sample(const VideoConfig &cfg, int width, int height) {
    std::vector<uint8_t> bgra(width * height * 4, 0);
    for (size_t i=2; i<bgra.size(); i+=4) bgra[i]=255; // red on little-endian BGRA
    return encodeRGBA(bgra.data(), width, height, width*4, {}, cfg, true);
}
static void verifyRed(const Jpeg &frame) {
    auto d = CFDataCreate(nullptr, frame.bytes.data(), frame.bytes.size());
    auto src = CGImageSourceCreateWithData(d, nullptr);
    auto image = CGImageSourceCreateImageAtIndex(src, 0, nullptr);
    assert(image);
    auto space = CGColorSpaceCreateDeviceRGB();
    uint8_t pixels[4]{};
    auto ctx = CGBitmapContextCreate(pixels,1,1,8,4,space,
        uint32_t(kCGImageAlphaNoneSkipLast) | uint32_t(kCGBitmapByteOrder32Big));
    CGContextDrawImage(ctx, CGRectMake(0,0,1,1),image);
    assert(pixels[0]>235 && pixels[1]<20 && pixels[2]<20);
    CGContextRelease(ctx); CGColorSpaceRelease(space); CGImageRelease(image); CFRelease(src); CFRelease(d);
}

int main(){
    DesktopFrame slot;
    auto a=slot.reset();
    auto red=sample({480,288,3}, 888,576);
    verifyRed(red);
    assert(red.size.width==444 && red.size.height==288);
    auto other=sample({480,288,3},960,540);
    assert(other.size.width==480 && other.size.height==270);
    slot.put(a,red);
    auto b=slot.reset();
    assert(slot.take().bytes.empty());
    slot.put(a,red); // completed after a switch
    assert(slot.take().bytes.empty());
    slot.put(b,other);
    auto current=slot.take();
    assert(current.size.width==480 && !current.bytes.empty() && slot.take().bytes.empty());
    slot.put(b,other);
    slot.discard();
    assert(slot.take().bytes.empty());
    assert(!validDisplayFrame(100,99,640,416,640,416)); // old, same size
    assert(!validDisplayFrame(100,110,640,416,640,360)); // acquired during size change
    assert(validDisplayFrame(100,110,640,416,640,416));

    AudioPipe pipe(7);
    pipe.connected(true);
    pipe.peer(7,true);
    int16_t pcm[480];
    float stereo[960];
    for (int tick=1;tick<=1000;++tick) {
        std::fill_n(pcm,480,tick);
        assert(pipe.submit(7,pcm,480,48000,1));
        if(tick % 50 == 1) b=slot.reset();
        slot.put(a,red);
        if (tick%50 == 5) slot.put(b,other);
        auto frame=slot.take();
        assert(frame.bytes.empty()==(tick%50 != 5));
        pipe.render(stereo,480);
        for(auto v:stereo)assert(v==tick/32768.0f);
    }
    assert(pipe.accepted==1000 && pipe.dropped==0);
    puts("PASS BGRA red pixel, 444x288/480x270, stale frames, 20 switches / 1000 synthetic PCM blocks");
}
