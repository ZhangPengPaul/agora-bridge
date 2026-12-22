#include "../macos/screen.hpp"
#include <cassert>
#include <cstdio>

int main() {
    const VideoConfig custom{640, 480, 8};
    assert(custom.valid() && !custom.validForCoreS3());
    assert(VideoConfig{}.validForCoreS3());
    for (auto bad : {VideoConfig{640, 480, 0}, VideoConfig{640, 480, 16},
                     VideoConfig{641, 480, 8}, VideoConfig{0, 480, 2},
                     VideoConfig{1280, 1280, 1}, VideoConfig{1600, 320, 3}})
        assert(!bad.valid());
    assert(custom.interval().count() == 125000);
    auto larger = previewSize(1920, 1080, {}, custom);
    assert(larger.width == 640 && larger.height == 360);
    auto vertical = previewSize(1080, 1920, {}, {720, 1280, 5});
    assert(vertical.width == 720 && vertical.height == 1280);
    assert(fitsPanel(640, 480, custom) && !fitsPanel(642, 480, custom));
    assert(!previewSize(1920, 1080, {}, {800, 0, 2}).width);
    assert(VideoConfig{}.bitrate() == 350 && custom.bitrate() > 350);
    assert(!ScreenTarget{}.enabled());
    const auto screen = ScreenTarget::parse("--jpeg-display", "123");
    const auto window = ScreenTarget::parse("--jpeg-window", "789");
    assert(screen.enabled() && screen.display && screen.id == 123);
    assert(window.enabled() && !window.display && window.id == 789);
    const auto mainScreen = ScreenTarget::mainDisplay(42);
    assert(mainScreen.enabled() && mainScreen.display && mainScreen.id == 42);
    assert(mainScreen.validForMain(42) && !mainScreen.validForMain(23));
    assert(window.validForMain(23) && screen.validForMain(23));
    try {
        ScreenTarget::mainDisplay(0);
        assert(false);
    } catch (const std::invalid_argument &) {}
    for (auto bad : {"", "0", "-1", "123a", " 2", "4294967295", "42949672960"}) {
        try {
            ScreenTarget::parse("--jpeg-window", bad);
            assert(false);
        } catch (const std::invalid_argument &) {}
    }
    try {
        ScreenTarget::parse("--desktop", "3");
        assert(false);
    } catch (const std::invalid_argument &) {}
    assert(fitsPanel(320,180) && fitsPanel(296,192));
    assert(fitsPanel(320,208) && !fitsPanel(320,209) && !fitsPanel(321,180) && !fitsPanel(0,0));
    auto check = [](int w, int h, int x, int y) {
        const auto scaled = previewSize(w, h);
        assert(scaled.width == x && scaled.height == y);
    };
    check(328,184,320,180);
    check(2560,1440,320,180);
    check(3024,1964,320,208);
    check(612,396,320,208);
    check(640,416,320,208);
    check(640,412,320,206); // SDK-aligned buffer without source metadata
    for (auto native : {PreviewSize{3024,1964}, PreviewSize{756,491}}) {
        auto actual = previewSize(640,412,native);
        assert(actual.width==320 && actual.height==208);
    }
    auto changing = previewSize(640,360,{756,491}); // old metadata during resize
    assert(changing.width==320 && changing.height==180);
    check(1920,1080,320,180);
    check(1280,1920,138,208);
    check(0,100,0,0);
    check(400,400,208,208);
    uint8_t bytes[] = {0xff,0xd8,0xff,0xc0,0xff,0xd9,0,0,0,0};
    assert(jpegLength(bytes, sizeof(bytes)) == 6);
    assert(jpegLength(bytes, 6) == 6);
    assert(!jpegLength(bytes, 5) && !jpegLength(nullptr,10));
    bytes[0] = 0;
    assert(!jpegLength(bytes, sizeof(bytes)));
    puts("PASS JPEG target and panel bounds");
}
